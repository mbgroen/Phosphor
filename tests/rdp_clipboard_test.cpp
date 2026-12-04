// End-to-end check of the RDP clipboard channel, using the app's RdpSession.
//
//   phosphor-rdp-clipboard-test <host> <port> <username> <password> <work dir>
//
// Connects, prints "connected", then reads commands from stdin:
//
//   text <file>    offer the UTF-8 text in <file> as our clipboard
//   image <file>   offer the picture in <file> as our clipboard
//   files <path>…  offer files and folders (tab-separated) as our clipboard
//   fetch          act as if the user switched away: fetch the server's files
//   quit
//
// Whatever the server puts on its clipboard is written to <work dir>:
// text to remote-<n>.txt, pictures to remote-<n>.png, and announced on stdout
// as "got text <file>" / "got image <file>". tests/rdp_clipboard_test.sh
// drives it against an xrdp container. RDP_SECURITY=tls|nla|rdp picks the
// security layer (default: negotiate). Certificates are accepted for this
// run only, so nothing is remembered.

#include "sessions/RdpSession.h"

#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QSocketNotifier>
#include <QTimer>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("phosphor-rdp-clipboard-test"));
    if (argc != 6) {
        fprintf(stderr, "usage: %s host port username password work-dir\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    const mode_t startMask = umask(022);
    umask(startMask);
    const QString user = QString::fromUtf8(argv[3]);
    const QString password = QString::fromUtf8(argv[4]);
    const QString work = QString::fromUtf8(argv[5]);
    const QVariantMap connection{
        {"id", "test"}, {"name", "test"}, {"proto", "rdp"}, {"host", QString::fromUtf8(argv[1])},
        {"port", QString::fromUtf8(argv[2]).toInt()}, {"username", user},
        {"rdp", QVariantMap{{"clipboard", true}, {"audio", qEnvironmentVariableIsSet("RDP_AUDIO")}, {"resolution", "1024x768"},
                            {"security", qEnvironmentVariable("RDP_SECURITY")}}}, // e.g. tls, nla, rdp
    };

    RdpSession session(connection, password);
    int exitCode = 0, received = 0;
    QObject::connect(&session, &Session::certificateRequested, [&] { session.answerCertificate(2); });
    QObject::connect(&session, &Session::credentialsRequested, [&] {
        session.provideCredentials(user, password, false);
    });
    QObject::connect(&session, &Session::statusChanged, [&] {
        fprintf(stderr, "status: %s %s\n", qPrintable(session.status()), qPrintable(session.message()));
        if (session.status() == QLatin1String("connected")) {
            // FreeRDP sets the umask to 077; the session must put ours back.
            const mode_t now = umask(022);
            umask(now);
            printf(now == startMask ? "connected\n" : "connected, but the umask changed to %03o\n", unsigned(now));
            QTimer::singleShot(1500, [&] { printf("files %s\n", session.acceptsFiles() ? "yes" : "no"); });
        }
        if (session.status() == QLatin1String("failed")) { exitCode = 1; app.quit(); }
    });
    QObject::connect(&session, &Session::remoteClipboard, [&](const QString &text) {
        const QString file = QStringLiteral("%1/remote-%2.txt").arg(work).arg(++received);
        QFile f(file);
        if (f.open(QIODevice::WriteOnly)) f.write(text.toUtf8());
        printf("got text %s\n", qPrintable(file));
    });
    QObject::connect(&session, &Session::remoteClipboardFiles, [&](const QStringList &paths) {
        printf("got files %s\n", qPrintable(paths.join(QLatin1Char('\t'))));
    });
    QObject::connect(&session, &Session::fileNotice, [&](const QString &text, qreal, bool done) {
        if (done) printf("notice %s\n", qPrintable(text));
    });
    QObject::connect(&session, &Session::remoteClipboardImage, [&](const QImage &image) {
        const QString file = QStringLiteral("%1/remote-%2.png").arg(work).arg(++received);
        image.save(file);
        printf("got image %s %dx%d\n", qPrintable(file), image.width(), image.height());
    });

    QSocketNotifier input(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&input, &QSocketNotifier::activated, [&] {
        char line[4096];
        if (!fgets(line, sizeof line, stdin)) { app.quit(); return; }
        const QString cmd = QString::fromUtf8(line).trimmed();
        const QString arg = cmd.section(QLatin1Char(' '), 1);
        if (cmd.startsWith(QLatin1String("text "))) {
            QFile f(arg);
            if (!f.open(QIODevice::ReadOnly)) { fprintf(stderr, "can't read %s\n", qPrintable(arg)); return; }
            session.sendClipboardText(QString::fromUtf8(f.readAll()));
            printf("offered text\n");
        } else if (cmd.startsWith(QLatin1String("image "))) {
            session.sendClipboardImage(QImage(arg));
            printf("offered image\n");
        } else if (cmd.startsWith(QLatin1String("files "))) {
            session.sendClipboardFiles(arg.split(QLatin1Char('\t')));
            printf("offered files\n");
        } else if (cmd == QLatin1String("fetch")) {
            session.viewDeactivated();
        } else if (cmd == QLatin1String("quit")) {
            app.quit();
        }
    });

    QTimer::singleShot(60000, [&] { fprintf(stderr, "timed out\n"); exitCode = 1; app.quit(); });
    session.start();
    app.exec();
    session.stop();
    return exitCode;
}
