// End-to-end check of a SPICE session, using the app's SpiceClientSession.
//
//   phosphor-spice-test <host> <port> [password]
//   phosphor-spice-test <file.vv>      (a console file, as Proxmox hands out)
//
// Prints what happens:
//   credentials                   the server asked for a password
//   connected <width>x<height>    the first picture arrived
//   key changed=<0|1>             Escape was sent; did the picture change
//                                 (tests/spice_test.sh boots QEMU into
//                                 SeaBIOS, where Escape opens the boot menu)
//   ok                            the session kept working for 2 more seconds
//   failed <message>              the session ended with this error
// Exit status 0 for "ok". With SPICE_EXPECT_FAIL=1 a failure is expected
// (wrong password) and exit status 0 means it failed cleanly.
// SPICE_SAVE=<file.png> saves the picture after the key.

#include "core/VvFile.h"
#include "sessions/SpiceSession.h"

#include <QGuiApplication>
#include <QImage>
#include <QTimer>
#include <cstdio>

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("phosphor-spice-test"));
    setvbuf(stdout, nullptr, _IOLBF, 0);
    const bool expectFail = qEnvironmentVariableIsSet("SPICE_EXPECT_FAIL");
    QVariantMap connection;
    QString password, initialPassword;
    if (argc == 2 && QString::fromUtf8(argv[1]).endsWith(QLatin1String(".vv"))) {
        const VvFile::Result vv = VvFile::read(QString::fromUtf8(argv[1]));
        if (!vv.error.isEmpty()) { printf("failed %s\n", qPrintable(vv.error)); return expectFail ? 0 : 1; }
        connection = vv.connection;
        QVariantMap spice = connection.value("spice").toMap();
        spice["resize"] = false;
        connection["spice"] = spice;
        password = initialPassword = vv.password; // a console file brings its password
        printf("file %s via %s\n", qPrintable(connection.value("name").toString()),
               qPrintable(spice.value("proxy").toString().isEmpty() ? QStringLiteral("direct") : spice.value("proxy").toString()));
    } else if (argc >= 3) {
        password = argc > 3 ? QString::fromUtf8(argv[3]) : QString();
        QVariantMap spice{{"resize", false}};
        // SPICE_TLS=1: the port is a TLS port (and the only one).
        if (qEnvironmentVariableIsSet("SPICE_TLS")) {
            spice["tlsPort"] = QString::fromUtf8(argv[2]).toInt();
            spice["tlsOnly"] = true;
        }
        connection = {
            {"id", "test"}, {"name", "test"}, {"proto", "spice"}, {"host", QString::fromUtf8(argv[1])},
            {"port", QString::fromUtf8(argv[2]).toInt()}, {"spice", spice},
        };
    } else {
        fprintf(stderr, "usage: %s host port [password] | %s file.vv\n", argv[0], argv[0]);
        return 2;
    }

    // A saved connection starts without its password here, so the sign-in
    // question is part of the test.
    SpiceClientSession session(connection, initialPassword);
    int exitCode = 1;
    bool connected = false, pictured = false;
    int asks = 0;
    auto finish = [&](int code) { exitCode = code; session.stop(); QTimer::singleShot(200, &app, &QCoreApplication::quit); };
    QObject::connect(&session, &Session::credentialsRequested, [&] {
        if (++asks > 1) { printf("failed %s\n", qPrintable(session.message())); session.cancelCredentials(); finish(expectFail ? 0 : 1); return; }
        printf("credentials\n");
        session.provideCredentials(QString(), password, false);
    });
    // A certificate this computer doesn't know: trust it, unless
    // SPICE_DISTRUST says to refuse.
    QObject::connect(&session, &Session::certificateRequested, [&] {
        const QVariantMap c = session.certificate();
        printf("certificate %s changed=%d\n", qPrintable(c.value("commonName").toString()), c.value("changed").toBool() ? 1 : 0);
        session.answerCertificate(qEnvironmentVariableIsSet("SPICE_DISTRUST") ? 0 : 1);
        if (qEnvironmentVariableIsSet("SPICE_DISTRUST")) finish(expectFail ? 0 : 1);
    });
    QObject::connect(&session, &Session::statusChanged, [&] {
        const auto st = session.statusValue();
        if (qEnvironmentVariableIsSet("SPICE_TEST_DEBUG")) fprintf(stderr, "status %s %s\n", qPrintable(session.status()), qPrintable(session.message()));
        if (st == Session::Status::Connected) connected = true;
        else if (st == Session::Status::Failed) {
            printf("failed %s\n", qPrintable(session.message().replace(QLatin1Char('\n'), QLatin1Char(' '))));
            finish(expectFail ? 0 : 1);
        }
    });
    QObject::connect(&session, &Session::frameUpdated, &app, [&](const QRect &) {
        if (!connected || pictured || session.frameImage().isNull()) return;
        pictured = true;
        printf("connected %dx%d\n", session.frameWidth(), session.frameHeight());
        // Let the picture settle, then press Escape and see the screen change.
        QTimer::singleShot(1500, &app, [&] {
            const QImage before = session.snapshotImage();
#if defined(Q_OS_MACOS)
            const quint32 scan = 0, vk = 0x35; // kVK_Escape
#elif defined(Q_OS_WIN)
            const quint32 scan = 0x01, vk = 0;
#else
            const quint32 scan = 9, vk = 0; // XKB keycode for Escape
#endif
            session.pointerEvent(10, 10, 0);
            session.keyEventEx(0xff1b, scan, vk, QString(), true);
            session.keyEventEx(0xff1b, scan, vk, QString(), false);
            QTimer::singleShot(2000, &app, [&, before] {
                const QImage after = session.snapshotImage();
                printf("key changed=%d\n", after != before ? 1 : 0);
                if (qEnvironmentVariableIsSet("SPICE_SAVE")) after.save(qEnvironmentVariable("SPICE_SAVE"));
                printf("ok\n");
                finish(expectFail ? 1 : 0);
            });
        });
    });
    QTimer::singleShot(30000, &app, [&] { printf("failed timed out (%s)\n", qPrintable(session.status())); finish(1); });
    session.start();
    app.exec();
    return exitCode;
}
