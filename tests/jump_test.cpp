// End-to-end check of "Connect through": an SSH session to a computer that
// only a jump host can reach, using the same classes as the app.
//
//   phosphor-jump-test <jump host> <jump port> <jump user> <jump password>
//                      <target host> <target port> <target user> <target password>
//
// The target's name is resolved by the jump host. Answers host key prompts
// with "only this time", so known_hosts is left alone. Prints "PASS" once the
// target's shell is up.
//
// With Docker:
//   docker network create phosphor-net
//   docker run -d --rm --name phosphor-jump --network phosphor-net -p 127.0.0.1:2223:22 alpine:3.22 sh -c \
//     'apk add -q openssh && ssh-keygen -A && adduser -D tester && echo tester:x | chpasswd &&
//      sed -i "s/^#\?AllowTcpForwarding.*/AllowTcpForwarding yes/" /etc/ssh/sshd_config && exec /usr/sbin/sshd -D -e'
//   docker run -d --rm --name phosphor-ssh-inside --network phosphor-net alpine:3.22 sh -c \
//     'apk add -q openssh && ssh-keygen -A && adduser -D inner && echo inner:y | chpasswd && exec /usr/sbin/sshd -D -e'
//   build/phosphor-jump-test 127.0.0.1 2223 tester x phosphor-ssh-inside 22 inner y

#include "sessions/SshSession.h"

#include <QGuiApplication>
#include <QTimer>
#include <cstdio>

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    if (argc != 9) {
        fprintf(stderr, "usage: %s jump-host jump-port jump-user jump-password host port user password\n", argv[0]);
        return 2;
    }
    const QVariantMap noConfig{{"agent", false}, {"sshConfig", false}};
    const QVariantMap target{
        {"id", "target"}, {"name", "target"}, {"proto", "ssh"}, {"host", QString::fromUtf8(argv[5])},
        {"port", QString::fromUtf8(argv[6]).toInt()}, {"username", QString::fromUtf8(argv[7])}, {"ssh", noConfig},
    };
    const QVariantMap jump{
        {"id", "jump"}, {"name", "jump"}, {"proto", "ssh"}, {"host", QString::fromUtf8(argv[1])},
        {"port", QString::fromUtf8(argv[2]).toInt()}, {"username", QString::fromUtf8(argv[3])}, {"ssh", noConfig},
        // What SessionManager::attachTunnel() sets for an SSH target.
        {"forward", QVariantList{QVariantMap{{"host", target.value("host")}, {"port", target.value("port")}}}},
    };
    const QString jumpPassword = QString::fromUtf8(argv[4]);
    const QString password = QString::fromUtf8(argv[8]);

    SshSession session(target, {});
    auto *tunnel = new SshSession(jump, {}, &session);
    session.setTunnel(tunnel);

    int exitCode = 1;
    auto finish = [&](bool ok, const QString &why) {
        printf("%s%s%s\n", ok ? "PASS" : "FAIL", why.isEmpty() ? "" : ": ", qPrintable(why));
        exitCode = ok ? 0 : 1;
        app.quit();
    };
    for (SshSession *s : {&session, tunnel}) {
        const QString pw = s == tunnel ? jumpPassword : password;
        QObject::connect(s, &Session::certificateRequested, s, [s] {
            printf("%s: host key of %s\n", qPrintable(s->name()), qPrintable(s->certificate().value("host").toString()));
            s->answerCertificate(2);
        });
        QObject::connect(s, &Session::credentialsRequested, s, [s, pw] {
            s->provideCredentials(s->connection().value("username").toString(), pw, false);
        });
        QObject::connect(s, &Session::statusChanged, s, [s] {
            printf("%s: %s %s\n", qPrintable(s->name()), qPrintable(s->status()), qPrintable(s->message()));
        });
    }
    QObject::connect(&session, &Session::statusChanged, &app, [&] {
        if (session.status() == QLatin1String("connected")) finish(true, {});
        else if (session.status() == QLatin1String("failed")) finish(false, session.message());
    });
    QTimer::singleShot(30000, &app, [&] { finish(false, QStringLiteral("timed out")); });
    session.start();
    app.exec();
    session.stop();
    return exitCode;
}
