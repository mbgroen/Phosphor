// End-to-end check of VNC sign-in, using the app's VncSession.
//
//   phosphor-vnc-auth-test <host> <port> <username> <password>
//
// Connects and prints what happens:
//   key <fingerprint> changed=<0|1>   the server-key question (answered "only
//                                     this time", so nothing is remembered,
//                                     unless VNC_TRUST=always)
//   connected <width>x<height>        signed in and the first picture arrived
//   ok                                the session kept working for 3 seconds
//                                     while we sent mouse moves and clipboard
//   failed <message>                  the session ended with this error
// With VNC_RESIZE=<width>x<height> the window is that size and the remote
// desktop should follow it ("Resize the remote screen to the window"):
//   resized <width>x<height>          the server changed its desktop to it
// Exit status 0 for "ok". With VNC_EXPECT_FAIL=1 a failure is expected
// (wrong password tests) and exit status 0 means it failed cleanly.

#include "sessions/VncSession.h"

#include <QGuiApplication>
#include <QImage>
#include <QElapsedTimer>
#include <QTimer>
#include <unistd.h>
#include <cstdio>
#include <memory>

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("phosphor-vnc-auth-test"));
    if (argc != 5) {
        fprintf(stderr, "usage: %s host port username password\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    const QString user = QString::fromUtf8(argv[3]);
    const QString password = QString::fromUtf8(argv[4]);
    const bool expectFail = qEnvironmentVariableIsSet("VNC_EXPECT_FAIL");
    const QVariantMap connection{
        {"id", "test"}, {"name", "test"}, {"proto", "vnc"}, {"host", QString::fromUtf8(argv[1])},
        {"port", QString::fromUtf8(argv[2]).toInt()}, {"username", user},
        // VNC_AUTH: a sign-in method, as chosen under Advanced (default automatic)
        {"vnc", QVariantMap{{"quality", "auto"}, {"auth", qEnvironmentVariable("VNC_AUTH", "automatic")},
                            {"scaling", qEnvironmentVariableIsSet("VNC_RESIZE") ? "resize" : "fit"}}},
    };
    QSize resizeTo;
    if (qEnvironmentVariableIsSet("VNC_RESIZE")) {
        const QStringList wh = qEnvironmentVariable("VNC_RESIZE").split(QLatin1Char('x'));
        // Phosphor asks for even sizes.
        if (wh.size() == 2) resizeTo = QSize(wh[0].toInt() & ~1, wh[1].toInt() & ~1);
    }

    VncSession session(connection, password);
    int exitCode = 1;
    bool connected = false, pictured = false;
    int credentialAsks = 0;
    QObject::connect(&session, &Session::certificateRequested, [&] {
        const QVariantMap c = session.certificate();
        printf("key %s changed=%d type=%s\n", qPrintable(c.value("fingerprint").toString()),
               c.value("changed").toBool() ? 1 : 0, qPrintable(c.value("keyType").toString()));
        session.answerCertificate(qEnvironmentVariable("VNC_TRUST") == QLatin1String("always") ? 1 : 2);
    });
    QObject::connect(&session, &Session::credentialsRequested, [&] {
        // A second request means the first password was refused.
        if (++credentialAsks > 1) { session.cancelCredentials(); return; }
        printf("credentials needUser=%d\n", session.needsUsername() ? 1 : 0);
        // VNC_STOP_AT_CREDENTIALS: only check that sign-in gets this far.
        if (qEnvironmentVariableIsSet("VNC_STOP_AT_CREDENTIALS")) { printf("ok\n"); fflush(stdout); _exit(0); }
        session.provideCredentials(user, password, false);
    });
    auto finish = [&](int code) { exitCode = code; session.stop(); QTimer::singleShot(200, &app, &QCoreApplication::quit); };
    QObject::connect(&session, &Session::statusChanged, [&] {
        const auto st = session.statusValue();
        if (qEnvironmentVariableIsSet("VNC_DEBUG")) fprintf(stderr, "status %d %s\n", int(st), qPrintable(session.message()));
        if (st == Session::Status::Connected && !connected) {
            connected = true;
        } else if (st == Session::Status::Failed) {
            printf("failed %s\n", qPrintable(session.message().replace(QLatin1Char('\n'), QLatin1Char(' '))));
            finish(expectFail ? 0 : 1);
        }
    });
    QObject::connect(&session, &Session::frameUpdated, &app, [&](const QRect &) {
        if (qEnvironmentVariableIsSet("VNC_DEBUG")) fprintf(stderr, "frame update (connected=%d)\n", connected);
        if (!connected || pictured || session.frameImage().isNull()) return;
        pictured = true;
        printf("connected %dx%d\n", session.frameImage().width(), session.frameImage().height());
        if (resizeTo.isValid()) {
            // The window is this size; the desktop should follow within a second.
            // The new picture arrives after the size change: look until it's there.
            auto *poll = new QTimer(&app);
            QObject::connect(poll, &QTimer::timeout, &app, [&, poll] {
                const QSize now = session.frameImage().size();
                if (now == resizeTo) { poll->stop(); printf("resized %dx%d\n", now.width(), now.height()); finish(0); }
            });
            poll->start(100);
            session.setViewportSize(resizeTo, 1.0);
            QTimer::singleShot(5000, &app, [&] {
                printf("failed still %dx%d\n", session.frameImage().width(), session.frameImage().height());
                finish(1);
            });
            return;
        }
        // Keep traffic going both ways for a while, then call it good.
        auto *tick = new QTimer(&app);
        auto n = std::make_shared<int>(0);
        QObject::connect(tick, &QTimer::timeout, [&, tick, n] {
            session.pointerEvent(10 + (*n * 7) % 300, 10 + (*n * 5) % 200, 0);
            if (*n % 10 == 0) session.sendClipboardText(QStringLiteral("phosphor test %1 ").arg(*n).repeated(200));
            if (++*n == 60) {
                tick->stop();
                if (session.statusValue() == Session::Status::Connected) {
                    printf("ok\n");
                    finish(expectFail ? 1 : 0);
                }
            }
        });
        tick->start(50);
    });
    QTimer::singleShot(60000, &app, [&] { printf("failed timeout\n"); finish(1); });
    // VNC_CANCEL_AFTER_MS: press Cancel after this long and report how long
    // closing the session took (it must not wait for the server).
    if (const int cancelMs = qEnvironmentVariableIntValue("VNC_CANCEL_AFTER_MS")) {
        QTimer::singleShot(cancelMs, &app, [&] {
            QElapsedTimer t;
            t.start();
            session.stop();
            session.~VncSession(); // what closing the session does: waits for the protocol thread
            printf("cancelled in %lld ms\n", t.elapsed());
            fflush(stdout);
            _exit(t.elapsed() < 1000 ? 0 : 1);
        });
    }

    session.start();
    app.exec();
    return exitCode;
}
