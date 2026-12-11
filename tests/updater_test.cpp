// Updates (Updater): comparing versions, the signature on a release's
// checksums, and the whole check-download-verify path against a stand-in
// for GitHub on this computer, with a key pair made for the test. Nothing
// goes to the internet. On macOS the download is a real disk image with a
// small signed app in it, as in a release.
//
// With --install, the test ends by quitting with the update ready; the
// helper then replaces a stand-in Phosphor.app (printed at the end) once
// the test has gone. Check it with: cat "<printed path>/Contents/Resources/version"
//
//   cmake --build build --target phosphor-updater-test && build/phosphor-updater-test

#include "core/Updater.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include <cstdio>

#include <sodium.h>

static int failures = 0;
static void check(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

static bool waitFor(const std::function<bool()> &done, int ms = 20000)
{
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
}

// Serves fixed files over HTTP, like GitHub's API and release downloads.
class Server : public QTcpServer
{
public:
    QHash<QByteArray, QByteArray> files;
    QList<QByteArray> requests;
    QByteArray userAgents;
    Server()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, s, [this, s] {
                    const QByteArray req = s->readAll();
                    const QByteArray path = req.split(' ').value(1);
                    requests << path;
                    for (const QByteArray &line : req.split('\n'))
                        if (line.toLower().startsWith("user-agent:")) userAgents += line.mid(11).trimmed() + '\n';
                    const bool found = files.contains(path);
                    const QByteArray body = files.value(path, "not found");
                    s->write((found ? "HTTP/1.1 200 OK\r\n" : "HTTP/1.1 404 Not Found\r\n")
                             + QByteArray("Content-Length: ") + QByteArray::number(body.size())
                             + "\r\nConnection: close\r\n\r\n" + body);
                    s->disconnectFromHost();
                });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
    }
    QByteArray url(const QByteArray &path) const { return "http://127.0.0.1:" + QByteArray::number(serverPort()) + path; }
};

static QByteArray sign(const QByteArray &data, const unsigned char *secret)
{
    QByteArray sig(crypto_sign_BYTES, 0);
    crypto_sign_detached(reinterpret_cast<unsigned char *>(sig.data()), nullptr,
                         reinterpret_cast<const unsigned char *>(data.constData()), quint64(data.size()), secret);
    return sig;
}

static bool run(const QString &program, const QStringList &args)
{
    QProcess p;
    p.start(program, args);
    return p.waitForFinished(60000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

// A small app as a release has it: on macOS a signed .app in a disk image.
static QByteArray makeRelease(const QTemporaryDir &dir, const QByteArray &version)
{
#if defined(Q_OS_MACOS)
    const QString root = dir.filePath(QStringLiteral("dmg-") + QString::fromLatin1(version));
    const QString app = root + QStringLiteral("/Phosphor.app/Contents");
    QDir().mkpath(app + QStringLiteral("/MacOS"));
    QFile plist(app + QStringLiteral("/Info.plist"));
    plist.open(QIODevice::WriteOnly);
    plist.write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict>"
                "<key>CFBundleExecutable</key><string>Phosphor</string>"
                "<key>CFBundleIdentifier</key><string>app.phosphor.updater-test</string></dict></plist>\n");
    plist.close();
    QFile exe(app + QStringLiteral("/MacOS/Phosphor"));
    exe.open(QIODevice::WriteOnly);
    exe.write("#!/bin/sh\nexit 0\n");
    exe.close();
    exe.setPermissions(exe.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
    QDir().mkpath(app + QStringLiteral("/Resources"));
    QFile v(app + QStringLiteral("/Resources/version"));
    v.open(QIODevice::WriteOnly);
    v.write(version);
    v.close();
    const QString dmg = dir.filePath(QStringLiteral("Phosphor-") + QString::fromLatin1(version) + QStringLiteral(".dmg"));
    if (!run(QStringLiteral("codesign"), {QStringLiteral("-s"), QStringLiteral("-"), QStringLiteral("--force"), root + QStringLiteral("/Phosphor.app")})
        || !run(QStringLiteral("hdiutil"), {QStringLiteral("create"), QStringLiteral("-quiet"), QStringLiteral("-fs"), QStringLiteral("HFS+"),
                                           QStringLiteral("-srcfolder"), root, QStringLiteral("-volname"), QStringLiteral("Phosphor"), dmg}))
        return {};
    QFile f(dmg);
    f.open(QIODevice::ReadOnly);
    return f.readAll();
#else
    Q_UNUSED(dir)
    return "#!/bin/sh\necho " + version + "\n";
#endif
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Phosphor"));
    app.setApplicationName(QStringLiteral("Phosphor-updater-test")); // its own settings and cache
    app.setApplicationVersion(QStringLiteral("0.3.0"));
    const bool install = app.arguments().contains(QStringLiteral("--install"));
    QSettings().clear();

    // Versions
    check(Updater::isNewer(QStringLiteral("v0.3.1"), QStringLiteral("0.3.0")), "0.3.1 is newer than 0.3.0");
    check(Updater::isNewer(QStringLiteral("v0.10.0"), QStringLiteral("0.9.9")), "0.10.0 is newer than 0.9.9");
    check(Updater::isNewer(QStringLiteral("1.0"), QStringLiteral("0.9.9")), "1.0 is newer than 0.9.9");
    check(!Updater::isNewer(QStringLiteral("v0.3.0"), QStringLiteral("0.3.0")), "the same version isn't newer");
    check(!Updater::isNewer(QStringLiteral("v0.2.2"), QStringLiteral("0.3.0")), "an older one isn't");
    check(!Updater::isNewer(QStringLiteral("nightly"), QStringLiteral("0.3.0")), "a tag that isn't a version isn't");

    // Signatures
    if (sodium_init() < 0) { puts("libsodium didn't start"); return 1; }
    unsigned char pk[crypto_sign_PUBLICKEYBYTES], sk[crypto_sign_SECRETKEYBYTES];
    crypto_sign_keypair(pk, sk);
    const QByteArray publicKey(reinterpret_cast<const char *>(pk), sizeof pk);
    unsigned char otherPk[crypto_sign_PUBLICKEYBYTES], otherSk[crypto_sign_SECRETKEYBYTES];
    crypto_sign_keypair(otherPk, otherSk);

    const QByteArray text = "abc  Phosphor-9.9.9-macOS-arm64.dmg\n";
    check(Updater::verifySignature(text, sign(text, sk), publicKey), "a signature from the key is accepted");
    check(!Updater::verifySignature(text + "x", sign(text, sk), publicKey), "a changed file is refused");
    check(!Updater::verifySignature(text, sign(text, otherSk), publicKey), "a signature from another key is refused");
    check(!Updater::verifySignature(text, QByteArray(), publicKey), "no signature is refused");
    check(!Updater::verifySignature(text, sign(text, sk), QByteArray()), "without a key nothing is accepted");

    const QByteArray sha(64, 'a');
    const QByteArray sums = sha + "  Phosphor-9.9.9-macOS-arm64.dmg\n" + QByteArray(64, 'b') + " *Phosphor-9.9.9-windows-x64-setup.exe\n";
    check(Updater::checksumFor(sums, QStringLiteral("Phosphor-9.9.9-macOS-arm64.dmg")) == sha, "a checksum is found by name");
    check(Updater::checksumFor(sums, QStringLiteral("Phosphor-9.9.9-windows-x64-setup.exe")) == QByteArray(64, 'b'), "also in binary mode");
    check(Updater::checksumFor(sums, QStringLiteral("Phosphor-9.9.9")).isEmpty(), "and only for the whole name");

    // The whole path, against the stand-in.
    QTemporaryDir dir;
#if defined(Q_OS_MACOS)
    const QString suffix = QStringLiteral("-macOS-arm64.dmg");
#elif defined(Q_OS_WIN)
    const QString suffix = QStringLiteral("-windows-x64-setup.exe");
#else
    const QString suffix = QStringLiteral("-linux-x86_64.AppImage");
#endif
    const QByteArray assetName = "Phosphor-9.9.9" + suffix.toUtf8();
    const QByteArray asset = makeRelease(dir, "9.9.9");
    check(!asset.isEmpty(), "a release to download was made");

    Server server;
    auto publish = [&](const QByteArray &tag, const QByteArray &assetBody, const QByteArray &signingKey) {
        const QByteArray sumsText = QCryptographicHash::hash(assetBody, QCryptographicHash::Sha256).toHex() + "  " + assetName + "\n";
        server.files["/dl/" + assetName] = assetBody;
        server.files["/dl/SHA256SUMS.txt"] = sumsText;
        server.files["/dl/SHA256SUMS.txt.sig"] = sign(sumsText, reinterpret_cast<const unsigned char *>(signingKey.constData()));
        QJsonArray assets;
        for (const QByteArray &n : {assetName, QByteArray("SHA256SUMS.txt"), QByteArray("SHA256SUMS.txt.sig"),
                                    QByteArray("Phosphor-9.9.9-other-platform.zip")})
            assets.append(QJsonObject{{"name", QString::fromUtf8(n)}, {"browser_download_url", QString::fromUtf8(server.url("/dl/" + n))}});
        server.files["/latest"] = QJsonDocument(QJsonObject{{"tag_name", QString::fromUtf8(tag)},
                                                            {"html_url", "https://example.invalid/release"},
                                                            {"assets", assets}}).toJson();
    };
    const QByteArray secret(reinterpret_cast<const char *>(sk), sizeof sk);
    const QByteArray otherSecret(reinterpret_cast<const char *>(otherSk), sizeof otherSk);

    const QString target = dir.filePath(QStringLiteral("installed/Phosphor.app"));
    QDir().mkpath(target + QStringLiteral("/Contents/Resources"));
    { QFile v(target + QStringLiteral("/Contents/Resources/version")); v.open(QIODevice::WriteOnly); v.write("0.3.0"); }

    Updater u;
    u.setAutoCheck(false); // only when asked, in this test
    u.setEndpoint(QUrl(QString::fromUtf8(server.url("/latest"))));
    u.setCurrentVersion(QStringLiteral("0.3.0"));
    auto settled = [&] { return u.state() != QLatin1String("checking") && u.state() != QLatin1String("downloading"); };

    // Up to date
    publish("v0.3.0", asset, secret);
    u.setPublicKey(publicKey);
    u.setInstallTarget(suffix, target);
    u.checkNow();
    check(waitFor(settled) && u.state() == QLatin1String("upToDate") && !u.showUpdate(), "the same version: up to date");
    check(server.userAgents.trimmed() == "Phosphor/0.3.0", "the check says only which program it is");

    // Where it can't install (no key): only says so.
    publish("v9.9.9", asset, secret);
    u.setPublicKey({});
    u.checkNow();
    check(waitFor(settled) && u.state() == QLatin1String("available") && u.showUpdate() && u.latestVersion() == QLatin1String("9.9.9"),
          "without a key, a newer version is only announced");
    check(!server.requests.contains("/dl/" + assetName), "and nothing is downloaded");
    check(u.releasePage() == QUrl(QStringLiteral("https://example.invalid/release")), "with a link to its page");

    // Signed by another key: refused.
    u.setPublicKey(publicKey);
    publish("v9.9.9", asset, otherSecret);
    u.checkNow();
    check(waitFor(settled) && u.state() == QLatin1String("available") && u.error().contains(QLatin1String("signed")),
          "checksums signed by another key are refused");
    check(!server.requests.contains("/dl/" + assetName), "before downloading the update itself");
    check(u.showUpdate(), "and the version is still announced, with its page");

    // Signed, but the download was changed.
    publish("v9.9.9", asset, secret);
    server.files["/dl/" + assetName] = asset + "tampered";
    u.checkNow();
    check(waitFor(settled) && u.state() == QLatin1String("available") && u.error().contains(QLatin1String("checksum")),
          "a download that doesn't match its checksum is refused");
    check(!QFile::exists(u.downloadedFile()) && !QFile::exists(u.downloadedFile() + QStringLiteral(".part")), "and removed");

    // Skipping a version: not downloaded, not shown.
    publish("v9.9.9", asset, secret);
    u.skipVersion();
    check(!u.showUpdate(), "a skipped version isn't shown");
    server.requests.clear();

    // All in order.
    u.checkNow(); // asking again shows it again
    check(waitFor(settled, 60000) && u.state() == QLatin1String("ready"), "a signed, matching update is downloaded and ready");
    check(u.error().isEmpty() && u.showUpdate() && u.progress() == 1.0, "and shown, ready to install");
    check(QSettings().value(QStringLiteral("updates/lastCheck")).toDateTime().isValid(), "the time of the check is kept");
#if defined(Q_OS_MACOS)
    const QString staged = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/updates/Phosphor.app");
    QFile staging(staged + QStringLiteral("/Contents/Resources/version"));
    check(staging.open(QIODevice::ReadOnly) && staging.readAll() == "9.9.9", "the app was taken out of the disk image");
    check(!QFile::exists(u.downloadedFile()), "and the disk image removed");
#endif
    QFile still(target + QStringLiteral("/Contents/Resources/version"));
    check(still.open(QIODevice::ReadOnly) && still.readAll() == "0.3.0", "nothing is replaced while Phosphor runs");

    printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    if (install && !failures) {
        dir.setAutoRemove(false);
        printf("INSTALL TARGET %s\n", qPrintable(target));
        fflush(stdout);
        QTimer::singleShot(0, &app, &QCoreApplication::quit);
        app.exec(); // quitting hands over to the helper
        return 0;
    }
    QSettings().clear();
    QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).removeRecursively();
    return failures ? 1 : 0;
}
