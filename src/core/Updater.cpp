#include "Updater.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QVersionNumber>

#include <sodium.h>

#include <memory>

namespace {

// The public half of the key that signs each release's SHA256SUMS.txt
// (64 hex digits, Ed25519). The private half is a secret of the release
// workflow and never leaves it (packaging/UPDATES.md). Without a key,
// Phosphor would only say there's a new version and link to it.
constexpr char kReleaseKey[] = "c0b896f2797e20da73afbd04317a2277f93c5eee81486f0be36cf8e41c4533e6";

constexpr char kLatestRelease[] = "https://api.github.com/repos/mbgroen/Phosphor/releases/latest";
constexpr int kCheckEveryHours = 24;

QString updatesDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/updates");
}

QString version(QString tag)
{
    if (tag.startsWith(QLatin1Char('v')) || tag.startsWith(QLatin1Char('V'))) tag.remove(0, 1);
    return tag.trimmed();
}

} // namespace

Updater::Updater(QObject *parent)
    : QObject(parent)
    , m_net(new QNetworkAccessManager(this))
    , m_endpoint(QString::fromLatin1(kLatestRelease))
    , m_current(QCoreApplication::applicationVersion())
    , m_publicKey(QByteArray::fromHex(kReleaseKey))
{
    if (!enabled()) return;
    QSettings s;
    m_autoCheck = s.value(QStringLiteral("updates/autoCheck"), true).toBool();
    // A download from an earlier run was installed then, or isn't wanted any more.
    QDir(updatesDir()).removeRecursively();
    detectInstall();

    connect(qApp, &QCoreApplication::aboutToQuit, this, &Updater::installOnQuit);
    // Not right at the start: let Phosphor open first.
    QTimer::singleShot(10'000, this, &Updater::scheduledCheck);
    m_timer.setInterval(60 * 60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, &Updater::scheduledCheck);
    m_timer.start();
}

Updater::~Updater()
{
    if (m_reply) m_reply->abort();
}

void Updater::detectInstall()
{
#ifdef PHOSPHOR_SELF_UPDATE
    const QString dir = QCoreApplication::applicationDirPath();
#if defined(Q_OS_MACOS)
    // The app in a folder we can write to; not straight from the disk image,
    // and not from where macOS runs downloaded apps it hasn't let move yet.
    const QString app = QDir(dir + QStringLiteral("/../..")).canonicalPath();
    const QFileInfo parent(QFileInfo(app).absolutePath());
    if (QSysInfo::currentCpuArchitecture() == QLatin1String("arm64") && app.endsWith(QLatin1String(".app"))
        && !app.contains(QLatin1String("/AppTranslocation/")) && !app.startsWith(QLatin1String("/Volumes/"))
        && parent.isWritable() && QFileInfo(app).isWritable()) {
        m_assetSuffix = QStringLiteral("-macOS-arm64.dmg");
        m_installTarget = app;
    }
#elif defined(Q_OS_WIN)
    // Installed with the setup program (the portable folder has no uninstaller).
    if (QFileInfo::exists(dir + QStringLiteral("/Uninstall.exe"))) {
        m_assetSuffix = QStringLiteral("-windows-x64-setup.exe");
        m_installTarget = dir;
    }
#elif defined(Q_OS_LINUX)
    // The AppImage tells us where it is.
    const QString image = qEnvironmentVariable("APPIMAGE");
    if (!image.isEmpty() && QSysInfo::currentCpuArchitecture() == QLatin1String("x86_64")
        && QFileInfo(QFileInfo(image).absolutePath()).isWritable()) {
        m_assetSuffix = QStringLiteral("-linux-x86_64.AppImage");
        m_installTarget = image;
    }
#endif
#endif
}

void Updater::setAutoCheck(bool on)
{
    if (on == m_autoCheck) return;
    m_autoCheck = on;
    if (!enabled()) return;
    QSettings().setValue(QStringLiteral("updates/autoCheck"), on);
    emit autoCheckChanged();
    if (on) scheduledCheck();
}

bool Updater::showUpdate() const
{
    // Ready to install, or newer but not to be installed from here (or the
    // download failed): then with a link to its page. While it downloads,
    // nothing yet; that's usually done in a moment.
    if (m_state != QLatin1String("available") && m_state != QLatin1String("ready")) return false;
    return QSettings().value(QStringLiteral("updates/skipped")).toString() != m_latest;
}

QString Updater::lastChecked() const
{
    const QDateTime t = QSettings().value(QStringLiteral("updates/lastCheck")).toDateTime();
    return t.isValid() ? QLocale().toString(t, QLocale::ShortFormat) : QString();
}

void Updater::setState(const QString &state, const QString &error)
{
    m_state = state;
    m_error = error;
    emit stateChanged();
}

bool Updater::isNewer(const QString &a, const QString &b)
{
    const QVersionNumber va = QVersionNumber::fromString(version(a));
    const QVersionNumber vb = QVersionNumber::fromString(version(b));
    return !va.isNull() && QVersionNumber::compare(va, vb) > 0;
}

bool Updater::verifySignature(const QByteArray &data, const QByteArray &signature, const QByteArray &publicKey)
{
    static const bool ready = sodium_init() >= 0;
    if (!ready || signature.size() != crypto_sign_BYTES || publicKey.size() != crypto_sign_PUBLICKEYBYTES) return false;
    return crypto_sign_verify_detached(reinterpret_cast<const unsigned char *>(signature.constData()),
                                       reinterpret_cast<const unsigned char *>(data.constData()), quint64(data.size()),
                                       reinterpret_cast<const unsigned char *>(publicKey.constData())) == 0;
}

QByteArray Updater::checksumFor(const QByteArray &sums, const QString &name)
{
    for (const QByteArray &line : sums.split('\n')) {
        // "<hex>  <name>", or "<hex> *<name>" for binary mode
        const QByteArray l = line.trimmed();
        const int space = l.indexOf(' ');
        if (space != 64) continue;
        QByteArray file = l.mid(space).trimmed();
        if (file.startsWith('*')) file.remove(0, 1);
        if (file == name.toUtf8()) return l.left(64).toLower();
    }
    return {};
}

void Updater::scheduledCheck()
{
    if (!m_autoCheck || m_state == QLatin1String("checking") || m_state == QLatin1String("downloading")
        || m_state == QLatin1String("ready"))
        return;
    const QDateTime last = QSettings().value(QStringLiteral("updates/lastCheck")).toDateTime();
    if (last.isValid() && last.secsTo(QDateTime::currentDateTimeUtc()) < kCheckEveryHours * 3600 - 600) return;
    check(false);
}

void Updater::check(bool manual)
{
    QNetworkRequest req(m_endpoint);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Phosphor/%1").arg(m_current));
    req.setTransferTimeout(30'000);
    QNetworkReply *reply = m_net->get(req);
    setState(QStringLiteral("checking"));
    connect(reply, &QNetworkReply::finished, this, [this, reply, manual] { onRelease(reply, manual); });
}

void Updater::checkNow()
{
    if (!enabled()) return;
    if (m_state == QLatin1String("checking") || m_state == QLatin1String("downloading")) return;
    if (m_state == QLatin1String("ready")) { emit stateChanged(); return; }
    check(true);
}

void Updater::onRelease(QNetworkReply *reply, bool manual)
{
    reply->deleteLater();
    const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
    if (reply->error() != QNetworkReply::NoError || release.value(QLatin1String("tag_name")).toString().isEmpty()) {
        // A check in the background that didn't work is tried again later,
        // without a word; one you asked for says why.
        if (manual) setState(QStringLiteral("failed"), tr("Couldn't reach GitHub to check for updates."));
        else setState(QStringLiteral("idle"));
        return;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("updates/lastCheck"), QDateTime::currentDateTimeUtc());

    const QString tag = release.value(QLatin1String("tag_name")).toString();
    if (!isNewer(tag, m_current)) {
        m_latest = version(tag);
        setState(QStringLiteral("upToDate"));
        return;
    }
    m_latest = version(tag);
    m_page = QUrl(release.value(QLatin1String("html_url")).toString());
    if (manual) settings.remove(QStringLiteral("updates/skipped")); // asked: show it again

    m_assetUrl = m_sumsUrl = m_sigUrl = QUrl();
    m_assetName.clear();
    for (const QJsonValue &v : release.value(QLatin1String("assets")).toArray()) {
        const QJsonObject a = v.toObject();
        const QString name = a.value(QLatin1String("name")).toString();
        const QUrl url(a.value(QLatin1String("browser_download_url")).toString());
        if (name == QLatin1String("SHA256SUMS.txt")) m_sumsUrl = url;
        else if (name == QLatin1String("SHA256SUMS.txt.sig")) m_sigUrl = url;
        else if (!m_assetSuffix.isEmpty() && name.startsWith(QLatin1String("Phosphor-")) && name.endsWith(m_assetSuffix)) {
            m_assetUrl = url;
            m_assetName = name;
        }
    }
    const bool skipped = settings.value(QStringLiteral("updates/skipped")).toString() == m_latest;
    if (canInstall() && !skipped && m_assetUrl.isValid() && m_sumsUrl.isValid() && m_sigUrl.isValid()) {
        startDownload();
        return;
    }
    setState(QStringLiteral("available"));
}

void Updater::skipVersion()
{
    QSettings().setValue(QStringLiteral("updates/skipped"), m_latest);
    if (m_reply) m_reply->abort();
    m_restart = false;
    // Nothing is installed when you quit.
    if (m_state == QLatin1String("ready") || m_state == QLatin1String("downloading")) setState(QStringLiteral("available"));
    else emit stateChanged();
}

// ---- download and check ----

void Updater::startDownload()
{
    m_progress = 0;
    emit progressChanged();
    setState(QStringLiteral("downloading"));
    fetchSums();
}

void Updater::fetchSums()
{
    auto fail = [this](const QString &why) {
        qWarning("Update: %s", qPrintable(why));
        setState(QStringLiteral("available"), why);
    };
    QNetworkRequest req(m_sumsUrl);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Phosphor/%1").arg(m_current));
    req.setTransferTimeout(60'000);
    QNetworkReply *sums = m_net->get(req);
    connect(sums, &QNetworkReply::finished, this, [this, sums, fail] {
        sums->deleteLater();
        if (sums->error() != QNetworkReply::NoError) return fail(tr("Couldn't download the update."));
        m_sums = sums->readAll();
        QNetworkRequest req(m_sigUrl);
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Phosphor/%1").arg(m_current));
        req.setTransferTimeout(60'000);
        QNetworkReply *sig = m_net->get(req);
        connect(sig, &QNetworkReply::finished, this, [this, sig, fail] {
            sig->deleteLater();
            if (sig->error() != QNetworkReply::NoError) return fail(tr("Couldn't download the update."));
            if (!verifySignature(m_sums, sig->readAll(), m_publicKey))
                return fail(tr("The update isn't signed by Phosphor's release key, so it wasn't installed."));
            if (checksumFor(m_sums, m_assetName).isEmpty())
                return fail(tr("The update has no checksum, so it wasn't installed."));
            fetchAsset();
        });
    });
}

void Updater::fetchAsset()
{
    QDir().mkpath(updatesDir());
    m_file = updatesDir() + QLatin1Char('/') + m_assetName;
    m_download.setFileName(m_file + QStringLiteral(".part"));
    if (!m_download.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setState(QStringLiteral("available"), tr("Couldn't save the update."));
        return;
    }
    QNetworkRequest req(m_assetUrl);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Phosphor/%1").arg(m_current));
    req.setTransferTimeout(120'000); // without progress
    m_reply = m_net->get(req);
    auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
    connect(m_reply, &QNetworkReply::readyRead, this, [this, hash] {
        const QByteArray chunk = m_reply->readAll();
        hash->addData(chunk);
        m_download.write(chunk);
    });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        m_progress = total > 0 ? double(got) / total : 0;
        emit progressChanged();
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, hash] {
        QNetworkReply *reply = m_reply;
        reply->deleteLater();
        const QByteArray rest = reply->readAll();
        hash->addData(rest);
        m_download.write(rest);
        const bool written = m_download.flush() && m_download.error() == QFileDevice::NoError;
        m_download.close();
        auto fail = [this](const QString &why) {
            QFile::remove(m_download.fileName());
            if (!why.isEmpty()) qWarning("Update: %s", qPrintable(why));
            setState(QStringLiteral("available"), why);
        };
        if (reply->error() == QNetworkReply::OperationCanceledError) return fail({}); // skipped
        if (reply->error() != QNetworkReply::NoError) return fail(tr("Couldn't download the update."));
        if (!written) return fail(tr("Couldn't save the update."));
        if (hash->result().toHex() != checksumFor(m_sums, m_assetName))
            return fail(tr("The download doesn't match the release's checksum, so it wasn't installed."));
        QFile::remove(m_file);
        if (!QFile::rename(m_download.fileName(), m_file)) return fail(tr("Couldn't save the update."));
        m_progress = 1;
        emit progressChanged();
        QString error;
        if (!prepare(&error)) return fail(error);
    });
}

// Gets the checked download ready to put in place, so quitting is quick.
bool Updater::prepare(QString *error)
{
#if defined(Q_OS_MACOS)
    // Copy the app out of the disk image.
    m_staged = updatesDir() + QStringLiteral("/Phosphor.app");
    auto *p = new QProcess(this);
    const QString script = QStringLiteral(
        "set -e; mnt=$(mktemp -d); "
        "hdiutil attach -nobrowse -readonly -noautoopen -quiet -mountpoint \"$mnt\" \"$1\"; "
        "trap 'hdiutil detach -quiet \"$mnt\" || hdiutil detach -force -quiet \"$mnt\"; rmdir \"$mnt\"' EXIT; "
        "rm -rf \"$2\"; ditto \"$mnt/Phosphor.app\" \"$2\"; "
        "codesign --verify --deep --strict \"$2\"");
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        if (status != QProcess::NormalExit || code != 0) {
            qWarning("Update: unpacking failed: %s", p->readAllStandardError().constData());
            QDir(m_staged).removeRecursively();
            setState(QStringLiteral("available"), tr("Couldn't open the downloaded update."));
            return;
        }
        QFile::remove(m_file);
        setState(QStringLiteral("ready"));
    });
    p->start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), script, QStringLiteral("sh"), m_file, m_staged});
    Q_UNUSED(error)
    return true;
#elif defined(Q_OS_LINUX)
    m_staged = m_file;
    if (!QFile::setPermissions(m_staged, QFile::permissions(m_staged) | QFileDevice::ExeOwner | QFileDevice::ExeUser
                                             | QFileDevice::ExeGroup | QFileDevice::ExeOther)) {
        *error = tr("Couldn't save the update.");
        return false;
    }
    setState(QStringLiteral("ready"));
    return true;
#else
    m_staged = m_file;
    Q_UNUSED(error)
    setState(QStringLiteral("ready"));
    return true;
#endif
}

// ---- install ----

void Updater::restartToUpdate()
{
    if (m_state != QLatin1String("ready")) return;
    m_restart = true;
    QCoreApplication::quit();
}

// Phosphor is quitting with a checked update ready: a small helper waits
// until it has gone, puts the new version in place and, if asked, starts it.
// If anything fails, the installed version stays as it was.
void Updater::installOnQuit()
{
    if (m_state != QLatin1String("ready") || m_staged.isEmpty() || m_installTarget.isEmpty()) return;
    const QString pid = QString::number(QCoreApplication::applicationPid());
    const QString restart = m_restart ? QStringLiteral("1") : QStringLiteral("0");
#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
#if defined(Q_OS_MACOS)
    const QString script = QStringLiteral(
        "while kill -0 \"$1\" 2>/dev/null; do sleep 0.2; done; "
        "new=\"$3.update-$$\"; old=\"$3.old-$$\"; "
        "ditto \"$2\" \"$new\" || { rm -rf \"$new\"; exit 1; }; "
        "mv \"$3\" \"$old\" || { rm -rf \"$new\"; exit 1; }; "
        "if mv \"$new\" \"$3\"; then rm -rf \"$old\" \"$2\"; else mv \"$old\" \"$3\"; rm -rf \"$new\"; fi; "
        "[ \"$4\" = 1 ] && open \"$3\"; exit 0");
#else
    const QString script = QStringLiteral(
        "while kill -0 \"$1\" 2>/dev/null; do sleep 0.2; done; "
        "new=\"$3.update-$$\"; "
        "cp \"$2\" \"$new\" && chmod +x \"$new\" && mv -f \"$new\" \"$3\" || { rm -f \"$new\"; exit 1; }; "
        "rm -f \"$2\"; "
        "[ \"$4\" = 1 ] && { setsid \"$3\" >/dev/null 2>&1 < /dev/null & }; exit 0");
#endif
    QProcess::startDetached(QStringLiteral("/bin/sh"),
                            {QStringLiteral("-c"), script, QStringLiteral("sh"), pid, m_staged, m_installTarget, restart});
#elif defined(Q_OS_WIN)
    // The setup program, silently (Windows asks for permission as for any
    // installation), into the folder Phosphor is installed in.
    auto ps = [](const QString &s) { QString q = s; q.replace(QLatin1String("'"), QLatin1String("''")); return QLatin1Char('\'') + q + QLatin1Char('\''); };
    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    const QString command = QStringLiteral(
        "Wait-Process -Id %1 -ErrorAction SilentlyContinue; "
        "$p = Start-Process -FilePath %2 -ArgumentList '/S' -Wait -PassThru; "
        "Remove-Item -LiteralPath %2 -ErrorAction SilentlyContinue; "
        "if (%3 -and $p.ExitCode -eq 0) { Start-Process -FilePath %4 }")
        .arg(pid, ps(QDir::toNativeSeparators(m_staged)), m_restart ? QStringLiteral("$true") : QStringLiteral("$false"), ps(exe));
    QProcess::startDetached(QStringLiteral("powershell.exe"),
                            {QStringLiteral("-NoProfile"), QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
                             QStringLiteral("-Command"), command});
#endif
}
