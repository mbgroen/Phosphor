// End-to-end check of the SFTP code against a real SSH server, using the
// same classes as the app (SshSession, FileBrowser, TransferList).
//
//   phosphor-sftp-test <host> <port> <user> <key file> <key passphrase> <remote dir> <local dir>
//
// Uploads every entry of <local dir>/upload into <remote dir>, then downloads
// them back into <local dir>/download, so a `diff -r` of the two folders
// shows whether everything arrived intact. Answers the host key prompt with
// "only this time", so known_hosts is left alone.

#include "sessions/SshSession.h"
#include "sftp/FileBrowser.h"
#include "sftp/TransferList.h"

#include <QDir>
#include <QGuiApplication>
#include <QTimer>
#include <QUrl>
#include <cstdio>

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    if (argc != 8) {
        fprintf(stderr, "usage: %s host port user keyfile passphrase remote-dir local-dir\n", argv[0]);
        return 2;
    }
    const QString remoteDir = QString::fromUtf8(argv[6]);
    const QString localDir = QString::fromUtf8(argv[7]);
    const QVariantMap connection{
        {"id", "test"}, {"name", "test"}, {"proto", "ssh"}, {"host", QString::fromUtf8(argv[1])},
        {"port", QString::fromUtf8(argv[2]).toInt()}, {"username", QString::fromUtf8(argv[3])},
        {"ssh", QVariantMap{{"identityFile", QString::fromUtf8(argv[4])}, {"agent", false}, {"sshConfig", false}}},
        // SFTP_FILES_ONLY=1: no shell, as for a VNC session's Files panel.
        {"filesOnly", qEnvironmentVariableIsSet("SFTP_FILES_ONLY")},
    };
    const QString passphrase = QString::fromUtf8(argv[5]);

    SshSession session(connection, {});
    FileBrowser *files = session.files();
    auto *transfers = qobject_cast<TransferList *>(files->transfersObject());
    int exitCode = 1;
    auto fail = [&](const QString &why) {
        fprintf(stderr, "FAIL: %s\n", qPrintable(why));
        exitCode = 1;
        app.quit();
    };

    enum Stage { Connecting, Listing, Uploading, Relisting, Downloading } stage = Connecting;
    int pending = 0;
    QStringList uploaded;

    QObject::connect(&session, &Session::certificateRequested, [&] { session.answerCertificate(2); });
    QObject::connect(&session, &Session::credentialsRequested, [&] {
        if (session.askKind() == QLatin1String("passphrase")) session.provideCredentials({}, passphrase, false);
        else fail("asked for " + session.askKind());
    });
    QObject::connect(&session, &Session::statusChanged, [&] {
        printf("status: %s %s\n", qPrintable(session.status()), qPrintable(session.message()));
        if (session.status() == QLatin1String("connected") && stage == Connecting) {
            stage = Listing;
            files->open(remoteDir);
        } else if (session.status() == QLatin1String("failed")) {
            fail(session.message());
        }
    });
    QObject::connect(files, &FileBrowser::errorChanged, [&] { if (!files->error().isEmpty()) fail(files->error()); });
    QObject::connect(files, &FileBrowser::loadingChanged, [&] {
        if (files->loading()) return;
        if (stage == Listing) {
            printf("listed %s: %d entries\n", qPrintable(files->path()), files->count());
            stage = Uploading;
            QList<QUrl> urls;
            const QDir up(localDir + "/upload");
            for (const QString &name : up.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)) {
                urls << QUrl::fromLocalFile(up.filePath(name));
                uploaded << name;
            }
            printf("would replace: %s\n", qPrintable(files->conflicts(urls).join(", ")));
            pending = urls.size();
            files->upload(urls);
        } else if (stage == Relisting) {
            stage = Downloading;
            pending = uploaded.size();
            QDir().mkpath(localDir + "/download");
            files->download(uploaded, QUrl::fromLocalFile(localDir + "/download"));
        }
    });
    QObject::connect(transfers, &TransferList::transferEnded, [&](bool upload, const QString &, const QString &state) {
        printf("%s ended: %s\n", upload ? "upload" : "download", qPrintable(state));
        if (state != QLatin1String("done")) {
            const QModelIndex i = transfers->index(0);
            fail(transfers->data(i, TransferList::DetailRole).toString());
            return;
        }
        if (--pending > 0) return;
        if (stage == Uploading) {
            stage = Relisting;
            QTimer::singleShot(300, [&] { files->refresh(); }); // after the browser's own refresh
        } else if (stage == Downloading) {
            for (int i = 0; i < transfers->rowCount(); ++i)
                printf("  %s: %s\n", qPrintable(transfers->data(transfers->index(i), TransferList::NameRole).toString()),
                       qPrintable(transfers->data(transfers->index(i), TransferList::DetailRole).toString()));
            exitCode = 0;
            app.quit();
        }
    });

    QTimer::singleShot(60000, [&] { fail("timed out"); });
    session.start();
    app.exec();
    session.stop();
    printf(exitCode == 0 ? "OK\n" : "FAILED\n");
    return exitCode;
}
