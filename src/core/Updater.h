#pragma once

#include <QFile>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

// Keeps Phosphor up to date from its GitHub releases.
//
// Once a day (or with Check Now) it asks GitHub for the latest release. The
// request carries nothing about you or your connections: it's the same
// public page anyone can open, with "Phosphor/<version>" as the program.
//
// Where Phosphor can replace itself (the Mac app in a folder you can write
// to, the Windows installer, the Linux AppImage), a newer version is
// downloaded in the background and checked: the release's list of checksums
// must carry a valid signature from the Phosphor release key, and the
// download must match its checksum. It's then installed when Phosphor quits,
// or right away with Restart to Update. Anything that goes wrong leaves the
// installed version as it is. Elsewhere (the portable Windows folder, a
// distribution's package, a build of your own) it only says that there's a
// new version, with a link to its page.
class Updater : public QObject
{
    Q_OBJECT
    // False in a distribution's package: updates come from the package
    // manager, so nothing is checked or shown.
    Q_PROPERTY(bool enabled READ enabled CONSTANT)
    Q_PROPERTY(bool autoCheck READ autoCheck WRITE setAutoCheck NOTIFY autoCheckChanged)
    // "idle", "checking", "upToDate", "available" (newer version, not
    // downloaded: can't install here, or still to start), "downloading",
    // "ready" (downloaded and checked, installs on quit), "failed"
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY stateChanged)
    Q_PROPERTY(QUrl releasePage READ releasePage NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(bool canInstall READ canInstall CONSTANT)
    // A newer version that wasn't skipped: show it (banner, dot by Settings).
    Q_PROPERTY(bool showUpdate READ showUpdate NOTIFY stateChanged)
    Q_PROPERTY(QString lastChecked READ lastChecked NOTIFY stateChanged)

public:
    explicit Updater(QObject *parent = nullptr);
    ~Updater() override;

    static constexpr bool enabled()
    {
#ifdef PHOSPHOR_DISTRO_PACKAGE
        return false;
#else
        return true;
#endif
    }
    bool autoCheck() const { return m_autoCheck; }
    void setAutoCheck(bool on);
    QString state() const { return m_state; }
    QString latestVersion() const { return m_latest; }
    QUrl releasePage() const { return m_page; }
    QString error() const { return m_error; }
    double progress() const { return m_progress; }
    bool canInstall() const { return !m_assetSuffix.isEmpty() && !m_installTarget.isEmpty() && hasKey(); }
    bool showUpdate() const;
    QString lastChecked() const;

    Q_INVOKABLE void checkNow();
    // Don't mention this version again (a later one will be).
    Q_INVOKABLE void skipVersion();
    // Quit Phosphor, install, and start the new version.
    Q_INVOKABLE void restartToUpdate();

    // True if a is a later version than b ("0.3.1" > "0.3.0", "v1.0" > "0.9.9").
    static bool isNewer(const QString &a, const QString &b);
    // Whether the signature (64 bytes) of data is from the release key.
    static bool verifySignature(const QByteArray &data, const QByteArray &signature, const QByteArray &publicKey);
    // The checksum for a file name in a SHA256SUMS.txt ("<hex>  <name>").
    static QByteArray checksumFor(const QByteArray &sums, const QString &name);

    // For tests: another place to ask, another version to compare with,
    // another key. Not used by the app.
    void setEndpoint(const QUrl &url) { m_endpoint = url; }
    void setCurrentVersion(const QString &v) { m_current = v; }
    void setPublicKey(const QByteArray &key) { m_publicKey = key; }
    void setInstallTarget(const QString &assetSuffix, const QString &target)
    {
        m_assetSuffix = assetSuffix;
        m_installTarget = target;
    }
    QString downloadedFile() const { return m_file; }

signals:
    void autoCheckChanged();
    void stateChanged();
    void progressChanged();

private:
    void setState(const QString &state, const QString &error = {});
    void scheduledCheck();
    void check(bool manual);
    void onRelease(QNetworkReply *reply, bool manual);
    void startDownload();
    void fetchSums();
    void fetchAsset();
    bool prepare(QString *error);
    void installOnQuit();
    bool hasKey() const { return m_publicKey.size() == 32; }
    void detectInstall();

    QNetworkAccessManager *m_net;
    QUrl m_endpoint;
    QString m_current;
    QByteArray m_publicKey;
    bool m_autoCheck = true;
    QString m_state = QStringLiteral("idle");
    QString m_latest, m_error;
    QUrl m_page;
    double m_progress = 0;
    QTimer m_timer;

    // What to download and what it replaces.
    QString m_assetSuffix;      // e.g. "-macOS-arm64.dmg"
    QString m_installTarget;    // the Phosphor.app, setup folder or AppImage being replaced
    QUrl m_assetUrl, m_sumsUrl, m_sigUrl;
    QString m_assetName;
    QByteArray m_sums;
    QFile m_download;
    QPointer<QNetworkReply> m_reply;
    QString m_file;             // the checked download
    QString m_staged;           // ready to put in place (the unpacked app, the AppImage)
    bool m_restart = false;
};
