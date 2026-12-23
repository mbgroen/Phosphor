// Losing the server and reconnecting, with the app's VncSession.
//
//   phosphor-vnc-reconnect-test relay
//       No server needed: the RSA-AES relay is in the middle of a picture when
//       libvncclient closes its end. That must not end the process (SIGPIPE).
//   phosphor-vnc-reconnect-test drop|press|grow <host> <port> <username> <password> <rounds> [command]
//       drop   run `command`, which kills the server, wait for the session to
//              be lost and call reconnect() until it is back
//       press  call reconnect() while the session is busy, at varying moments
//       grow   run `command`, which changes the size of the remote desktop:
//              the picture must follow, in the same connection
//
// The mouse moves all the time. Prints "ok" and exits with 0 when every round
// went well; a crash or a signal shows as the shell's exit status.

#include "sessions/VncRsaAes.h"
#include "sessions/VncSession.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QProcess>
#include <QTimer>
#include <csignal>
#include <cstdio>
#ifndef _WIN32
#include <unistd.h>
#endif

static int relayTest()
{
    for (int round = 0; round < 50; ++round) {
        rfbSocket server, relayServer;
        if (!VncRsaAes::socketPair(&server, &relayServer)) return 1;
        const QByteArray key(16, 'k');
        auto in = std::make_unique<VncRsaAes::EaxChannel>(), out = std::make_unique<VncRsaAes::EaxChannel>();
        VncRsaAes::EaxChannel sender;
        if (!in->setKey(key) || !out->setKey(key) || !sender.setKey(key)) return 1;
        // Several messages at once, more than the socket pair holds, so the
        // relay is still writing them when the other end goes away.
        QByteArray picture;
        for (int i = 0; i < 20; ++i) picture += sender.seal(QByteArray(60000, 'p'));
        VncRsaAes::Relay relay(relayServer, picture, std::move(in), std::move(out));
        usleep(2000);
        ::close(relay.clientSocket()); // what rfbClientCleanup() does
        ::close(server);
    }
    printf("ok\n");
    return 0;
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("phosphor-vnc-reconnect-test"));
    setvbuf(stdout, nullptr, _IOLBF, 0);
#ifdef __linux__
    std::signal(SIGPIPE, SIG_IGN); // as main() does; on macOS the sockets must do without
#endif
    const QString mode = QString::fromLatin1(argc > 1 ? argv[1] : "");
    if (mode == QLatin1String("relay")) return relayTest();
    if (argc < 7) { fprintf(stderr, "usage: see the top of vnc_reconnect_test.cpp\n"); return 2; }
    const int rounds = QString::fromUtf8(argv[6]).toInt();
    const QString command = QString::fromUtf8(argc > 7 ? argv[7] : "");
    VncSession session({{"id", "test"}, {"name", "test"}, {"proto", "vnc"}, {"host", QString::fromUtf8(argv[2])},
                        {"port", QString::fromUtf8(argv[3]).toInt()}, {"username", QString::fromUtf8(argv[4])},
                        {"vnc", QVariantMap{{"quality", "auto"}, {"auth", "automatic"},
                                            {"scaling", qEnvironmentVariable("VNC_SCALING", "fit")}}}},
                       QString::fromUtf8(argv[5]));
    session.setViewportSize(QSize(1000, 700), 1.0);

    QObject::connect(&session, &Session::certificateRequested, &app, [&] { session.answerCertificate(2); });
    int round = 0;
    bool waiting = false; // this round's command or reconnect has been given
    QSize before;
    QElapsedTimer since, total;
    since.start();
    total.start();
    auto fail = [&](const QString &why) {
        printf("failed in round %d: %s\n", round, qPrintable(QString(why).replace(QLatin1Char('\n'), QLatin1Char(' '))));
        app.exit(1);
    };
    auto nextRound = [&] {
        waiting = false;
        if (++round >= rounds) { printf("ok\n"); app.exit(0); }
    };
    QObject::connect(&session, &Session::statusChanged, &app, [&] {
        since.restart();
        if (session.statusValue() != Session::Status::Connected) return;
        if (mode == QLatin1String("drop") && waiting) nextRound();
        if (mode == QLatin1String("press")) nextRound();
    });
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, &app, [&] {
        static int n = 0;
        ++n;
        session.pointerEvent(10 + (n * 7) % 300, 10 + (n * 5) % 200, 0);
        const auto status = session.statusValue();
        const bool up = status == Session::Status::Connected;
        const bool down = status == Session::Status::Failed || status == Session::Status::Closed;
        if (total.elapsed() > 55000) return fail(QStringLiteral("timeout, %1").arg(session.message()));
        if (mode == QLatin1String("drop")) {
            if (up && !waiting && since.elapsed() > 200) {
                waiting = true;
                QProcess::startDetached(command, {});
            } else if (down && since.elapsed() > 300) {
                since.restart(); // the server may still be starting
                session.reconnect();
            }
        } else if (mode == QLatin1String("press")) {
            if (down) return fail(session.message());
            if (up && since.elapsed() > (round * 37) % 300) session.reconnect();
        } else {
            if (down) return fail(session.message());
            const QSize now(session.frameWidth(), session.frameHeight());
            if (up && !waiting && since.elapsed() > 200) {
                waiting = true;
                before = now;
                QProcess::startDetached(command, {});
            } else if (up && waiting && now != before) {
                printf("size %dx%d\n", now.width(), now.height());
                since.restart();
                nextRound();
            } else if (waiting && since.elapsed() > 5000) {
                fail(QStringLiteral("the picture didn't follow the desktop"));
            }
        }
    });
    tick.start(5);
    session.start();
    const int code = app.exec();
    tick.stop();
    session.stop();
    return code;
}
