// Cancel must end an SSH connection at once, whatever the server does.
//
//   phosphor-ssh-cancel-test <host> <port> <cancel after ms>
//
// Starts a session, cancels it after the given time and closes it, as the
// app does when you press Cancel or close the session. Prints
// "cancelled in N ms": how long closing took (the app's window is frozen
// for that long, so it must stay near 0).

#include "sessions/SshSession.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QTimer>
#include <cstdio>

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    if (argc != 4) {
        fprintf(stderr, "usage: %s host port cancel-after-ms\n", argv[0]);
        return 2;
    }
    const QVariantMap connection{
        {"id", "test"}, {"name", "test"}, {"proto", "ssh"}, {"host", QString::fromUtf8(argv[1])},
        {"port", QString::fromUtf8(argv[2]).toInt()}, {"username", "nobody"},
        {"ssh", QVariantMap{{"agent", false}, {"sshConfig", false}}},
    };
    auto *session = new SshSession(connection, {});
    QObject::connect(session, &Session::statusChanged, [session] {
        fprintf(stderr, "status: %s %s\n", qPrintable(session->status()), qPrintable(session->message()));
    });
    session->start();
    QTimer::singleShot(QString::fromUtf8(argv[3]).toInt(), [&] {
        QElapsedTimer t;
        t.start();
        session->stop();
        delete session; // waits for the protocol thread
        printf("cancelled in %lld ms\n", t.elapsed() / 100 * 100); // rounded down to 100 ms steps
        app.quit();
    });
    return app.exec();
}
