#include "VncSession.h"
#include "VncRsaAes.h"
#include "VncCertificate.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QMetaObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QPointer>
#include <QRegularExpression>
#include <QThread>

#include <algorithm>
#include <cstdarg>
#include <cstring>
#include <mutex>
#include <vector>
#include <rfb/rfbclient.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

// libvncclient's log functions are global; route them to the session that
// owns the current protocol thread.
thread_local VncSession *t_current = nullptr;

void logInfo(const char *format, ...)
{
    char buf[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, sizeof buf, format, args);
    va_end(args);
    if (t_current) t_current->onLog(QString::fromLocal8Bit(buf).trimmed(), false);
}

void logError(const char *format, ...)
{
    char buf[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, sizeof buf, format, args);
    va_end(args);
    if (t_current) t_current->onLog(QString::fromLocal8Bit(buf).trimmed(), true);
}

char kTagStorage;
void *const kTag = &kTagStorage;

VncSession *self(rfbClient *c) { return static_cast<VncSession *>(rfbClientGetClientData(c, kTag)); }

char *cbGetPassword(rfbClient *c) { return self(c)->onGetPassword(); }
rfbCredential *cbGetCredential(rfbClient *c, int type) { return static_cast<rfbCredential *>(self(c)->onGetCredential(type)); }
rfbBool cbMalloc(rfbClient *c) { return self(c)->onMallocFramebuffer(c) ? TRUE : FALSE; }
void cbUpdate(rfbClient *c, int x, int y, int w, int h) { self(c)->onFramebufferUpdate(x, y, w, h); }
void cbFinished(rfbClient *c) { self(c)->onFinishedUpdate(); }
void cbCursor(rfbClient *c, int xh, int yh, int w, int h, int bpp) { self(c)->onCursorShape(xh, yh, w, h, bpp); }
void cbCutText(rfbClient *c, const char *text, int len) { self(c)->onCutText(QByteArray(text, len), false); }
void cbCutTextUtf8(rfbClient *c, const char *text, int len) { self(c)->onCutText(QByteArray(text, len), true); }
rfbBool cbRsaAes(rfbClient *c, uint32_t type) { return self(c)->onRsaAes(c, type) ? TRUE : FALSE; }

// libvncclient's extensions are global: register the RSA-AES sign-in once.
void registerRsaAes()
{
    static std::once_flag once;
    std::call_once(once, [] {
        static rfbClientProtocolExtension ext{};
        ext.securityTypes = VncRsaAes::kSecurityTypes;
        ext.handleAuthentication = cbRsaAes;
        rfbClientRegisterExtension(&ext);
    });
}

// Server keys the user trusted, per host:port (like ~/.ssh/known_hosts).
QString knownKeysFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/vnc-known-keys.json");
}

QJsonObject loadKnownKeys()
{
    QFile f(knownKeysFile());
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

void saveKnownKey(const QString &id, const QString &keyHash, const QString &fingerprint,
                  const QString &name = {})
{
    static QMutex mutex;
    QMutexLocker lock(&mutex);
    QJsonObject all = loadKnownKeys();
    QJsonObject entry{{"sha256", keyHash}, {"fingerprint", fingerprint}};
    if (!name.isEmpty()) entry.insert("name", name);
    all.insert(id, entry);
    QDir().mkpath(QFileInfo(knownKeysFile()).absolutePath());
    QSaveFile f(knownKeysFile());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(all).toJson());
        f.commit();
    }
}

// Encoding presets, roughly matching the picture-quality choices of common viewers.
struct QualityPreset { const char *encodings; int compress; int quality; bool jpeg; };

QualityPreset presetFor(const QString &q)
{
    if (q == QLatin1String("high"))   return {"zrle tight zlib hextile copyrect raw", 1, 9, false};
    if (q == QLatin1String("medium")) return {"tight zrle zlib hextile copyrect raw", 6, 6, true};
    if (q == QLatin1String("low"))    return {"tight zrle zlib hextile copyrect raw", 9, 2, true};
    return {"tight zrle ultra copyrect hextile zlib corre rre raw", 3, 8, true}; // automatic
}


constexpr int kConnectTimeoutMs = 15000;

bool isRsaAes(int t)
{
    return t == VncRsaAes::kRA2 || t == VncRsaAes::kRA2ne || t == VncRsaAes::kRA2_256 || t == VncRsaAes::kRA2ne_256;
}

// Whether libvncclient sends this kind of message (it quietly skips those a
// server is said not to support).
void allowMessage(rfbClient *client, int type, bool allow)
{
    uint8_t &bits = client->supportedMessages.client2server[type / 8];
    const uint8_t bit = uint8_t(1 << (type % 8));
    bits = allow ? bits | bit : bits & ~bit;
}

// The security types to allow for a sign-in method (Advanced tab), in the
// order of preference. libvncclient still picks by the server's order.
std::vector<uint32_t> authSchemesFor(const QString &method, bool allowNone)
{
    const std::vector<uint32_t> rsaAes{VncRsaAes::kRA2_256, VncRsaAes::kRA2, VncRsaAes::kRA2ne_256, VncRsaAes::kRA2ne};
    std::vector<uint32_t> list;
    if (method == QLatin1String("rsaaes")) list = rsaAes;
    else if (method == QLatin1String("vencrypt")) list = {rfbVeNCrypt, rfbTLS};
    else if (method == QLatin1String("vncpassword") || method == QLatin1String("vnc")) list = {rfbVncAuth};
    else if (method == QLatin1String("ard")) list = {rfbARD};
    else if (method == QLatin1String("mslogon")) list = {rfbUltraMSLogonII};
    else if (method == QLatin1String("none")) list = {rfbNoAuth};
    else {
        list = rsaAes;
        list.insert(list.end(), {rfbVeNCrypt, rfbTLS, rfbVncAuth, rfbARD, rfbUltraMSLogonII});
        if (allowNone) list.push_back(rfbNoAuth);
    }
    return list;
}

QString securityTypeName(int type)
{
    switch (type) {
    case rfbNoAuth: return QStringLiteral("None");
    case rfbVncAuth: return QStringLiteral("VNC password");
    case VncRsaAes::kRA2: case VncRsaAes::kRA2ne: case VncRsaAes::kRA2_256: case VncRsaAes::kRA2ne_256:
        return QStringLiteral("RSA-AES");
    case rfbTight: return QStringLiteral("Tight");
    case rfbUltra: return QStringLiteral("UltraVNC");
    case rfbTLS: return QStringLiteral("TLS");
    case rfbVeNCrypt: return QStringLiteral("VeNCrypt");
    case rfbARD: return QStringLiteral("Apple Remote Desktop");
    case rfbUltraMSLogonII: return QStringLiteral("MS-Logon");
    default: return QStringLiteral("type %1").arg(type);
    }
}

} // namespace

VncSession::VncSession(const QVariantMap &connection, const QString &password, QObject *parent)
    : Session(connection, parent)
    , m_username(connection.value("username").toString())
    , m_password(password)
{
    const QVariantMap vnc = connection.value("vnc").toMap();
    m_viewOnly = vnc.value("viewOnly").toBool();
    const QString scaling = vnc.value("scaling").toString();
    m_resizeRemote = scaling == QLatin1String("resize");
    loadZoom(scaling == QLatin1String("actual") ? 1.0 : 0.0);
}

VncSession::~VncSession()
{
    stop();
    if (m_thread.joinable()) m_thread.join();
}

void VncSession::start()
{
    if (m_thread.joinable()) m_thread.join();
    m_stop = false;
    m_wasConnected = false;
    m_authFailed = false;
    m_askedForPassword = false;
    m_sentRsaCredentials = false;
    m_lastError.clear();
    // Nothing of the previous connection may reach this one: not its late
    // messages (post()), nor input it didn't get round to sending, nor the
    // size it asked for (the server may be back at its own size).
    ++m_attempt;
    {
        QMutexLocker lock(&m_inputMutex);
        m_input.clear();
    }
    m_requested = QSize();
    m_dirty = QRect();
    m_pinnedCert.clear();
    m_onceCertFile.clear();
    if (holdForTunnel()) return;
    setStatus(Status::Connecting, tr("Connecting to %1…").arg(host()));
    m_thread = std::thread([this] { run(); });
}

void VncSession::stop()
{
    m_stop = true;
    abortSocket();
    {
        QMutexLocker lock(&m_credMutex);
        m_credCancelled = true;
        m_credCond.wakeAll();
    }
    if (m_status == Status::Connecting || m_status == Status::Authenticating || m_status == Status::Connected)
        setStatus(Status::Closed, {}, m_wasConnected ? QStringLiteral("completed") : QStringLiteral("failed"));
}

void VncSession::reconnect()
{
    m_stop = true;
    abortSocket();
    {
        QMutexLocker lock(&m_credMutex);
        m_credCancelled = true;
        m_credCond.wakeAll();
    }
    if (m_thread.joinable()) m_thread.join();
    {
        QMutexLocker lock(&m_credMutex);
        m_credCancelled = false;
        m_credReady = false;
    }
    start();
}

void VncSession::applySettings(rfbClient *client)
{
    const QVariantMap vnc = m_connection.value("vnc").toMap();
    const QualityPreset preset = presetFor(vnc.value("quality").toString());

    const QString custom = vnc.value("encodings").toString().trimmed();
    m_encodings = custom.isEmpty() ? QByteArray(preset.encodings) : custom.toLatin1();
    client->appData.encodingsString = m_encodings.constData();

    const int compress = vnc.value("compressLevel").toInt();
    client->appData.compressLevel = compress >= 0 ? compress : preset.compress;
    client->appData.qualityLevel = preset.quality;
    client->appData.enableJPEG = preset.jpeg ? TRUE : FALSE;
    client->appData.shareDesktop = vnc.value("shareSession", true).toBool() ? TRUE : FALSE;
    client->appData.viewOnly = FALSE; // we filter input ourselves so it can be toggled live
    client->appData.useRemoteCursor = vnc.value("localCursor", true).toBool() ? TRUE : FALSE;
    client->connectTimeout = kConnectTimeoutMs / 1000;
    client->readTimeout = 0; // some servers (iDRAC) take seconds per step; Cancel cuts the socket instead
    client->canHandleNewFBSize = TRUE;
}

void VncSession::run()
{
    t_current = this;
    rfbClientLog = logInfo;
    rfbClientErr = logError;

    registerRsaAes();
    const QByteArray hostBytes = host().toUtf8();
    const int port = m_connection.value("port").toInt();
    const QString method = m_connection.value("vnc").toMap().value("auth").toString();
    const bool automatic = method.isEmpty() || method == QLatin1String("automatic");
    // Automatic sign-in leaves out "None" at first: some servers (Dell iDRAC)
    // list it first but hang up when it's chosen, and libvncclient takes the
    // first type in the server's list that we allow. If the server offers
    // nothing else, the second attempt allows it.
    bool allowNone = !automatic;
    // Cleared when a trusted certificate turned out not to work and the
    // server also has RSA-AES.
    bool allowTls = true;

    // A certificate the user trusted before (VeNCrypt, see trustCertificate()).
    {
        const QJsonObject known = loadKnownKeys().value(QStringLiteral("cert:") + hostPortId()).toObject();
        const QString file = VncCertificate::fileFor(hostPortId());
        if (!known.isEmpty() && QFile::exists(file)) {
            m_pinnedCert = file;
        }
    }
    // VeNCrypt and TLS need a certificate we can check; home servers such as
    // wayvnc on a Raspberry Pi use a self-signed one, which libvncclient
    // refuses halfway through the handshake. They list VeNCrypt first but also
    // offer RSA-AES, which checks the server's key the way RealVNC Viewer
    // does. So without a trusted certificate, automatic sign-in goes straight
    // for that. (Hanging up on the handshake isn't harmless either: wayvnc
    // 0.9.1 keeps half a client for each, and crashes on it later.)
    m_preferRsaAes = automatic && m_pinnedCert.isEmpty();
    bool certAsked = false;

    rfbClient *client = nullptr;
    for (int attempt = 0;; ++attempt) {
        m_offeredTypes.clear();
        m_noCommonType = false;
        m_selectedType = -1;
        m_certRefused = false;
        m_wayvnc = false;
        client = rfbGetClient(8, 3, 4); // 32-bit RGBX
        rfbClientSetClientData(client, kTag, this);
        client->GetPassword = cbGetPassword;
        client->GetCredential = cbGetCredential;
        client->MallocFrameBuffer = cbMalloc;
        client->GotFrameBufferUpdate = cbUpdate;
        client->FinishedFrameBufferUpdate = cbFinished;
        client->GotCursorShape = cbCursor;
        client->GotXCutText = cbCutText;
        client->GotXCutTextUTF8 = cbCutTextUtf8;
        applySettings(client);
        std::vector<uint32_t> schemes = authSchemesFor(automatic ? QStringLiteral("automatic") : method, allowNone);
        if (!allowTls)
            schemes.erase(std::remove_if(schemes.begin(), schemes.end(),
                                         [](uint32_t t) { return t == rfbVeNCrypt || t == rfbTLS; }),
                          schemes.end());
        SetClientAuthSchemes(client, schemes.data(), int(schemes.size()));
        // libvncclient only uses the name to check a VeNCrypt certificate
        // (we open the connection ourselves). With a certificate the user
        // trusted, that exact certificate is the only one accepted, so the
        // name doesn't matter, and self-made certificates are often made out
        // to some other name (or, with OpenSSL 4, can't match any name at
        // all). An empty name tells OpenSSL not to check it.
#ifdef PHOSPHOR_DISTRO_PACKAGE
        // Debian's libvncclient uses GnuTLS, which always checks the name:
        // give it one the trusted certificate is made out to.
        const QByteArray pinnedName = m_pinnedCert.isEmpty() ? QByteArray() : VncCertificate::nameIn(m_pinnedCert);
        client->serverHost = strdup(m_pinnedCert.isEmpty() ? hostBytes.constData() : pinnedName.constData());
#else
        client->serverHost = strdup(m_pinnedCert.isEmpty() ? hostBytes.constData() : "");
#endif
        client->serverPort = port > 0 ? port : 5900;

        // Open the connection ourselves rather than in libvncclient, so Cancel
        // can stop it at any point (libvncclient's own connect and reads don't
        // look at anything we can signal). With a socket in place and
        // listenSpecified set, rfbInitClient skips its own connect step.
        const rfbSocket sock = rfbSocket(connectSocket(connectHost(), connectPort(0, client->serverPort)));
        if (sock != RFB_INVALID_SOCKET) {
            client->sock = sock;
            client->listenSpecified = TRUE;
            post([this] {
                if (m_status == Status::Connecting)
                    setStatus(Status::Connecting, tr("Waiting for %1 to answer…").arg(host()));
            });
        }

        m_client = client;
        int argc = 0;
        if (sock != RFB_INVALID_SOCKET && rfbInitClient(client, &argc, nullptr))
            break; // signed in

        // rfbInitClient frees the client (and closes the socket) on failure
        if (sock == RFB_INVALID_SOCKET) rfbClientCleanup(client);
        releaseSocket();
        m_client = nullptr;
        m_relay.reset();
        if (!m_stop && automatic && !allowNone && m_noCommonType
            && m_offeredTypes.contains(rfbNoAuth)) {
            allowNone = true; // the server only offers "None"
            m_lastError.clear();
            continue;
        }
        const bool offersRsaAes = std::any_of(m_offeredTypes.cbegin(), m_offeredTypes.cend(), isRsaAes);
        if (!m_stop && automatic && allowTls && !m_authFailed && !m_sentRsaCredentials
            && (m_selectedType == rfbVeNCrypt || m_selectedType == rfbTLS) && offersRsaAes) {
            allowTls = false; // the trusted certificate didn't work out; use RSA-AES
            m_lastError.clear();
            continue;
        }
        if (!m_stop && m_certRefused && !certAsked && !m_authFailed) {
            certAsked = true; // VeNCrypt only: ask about the certificate
            if (trustCertificate()) {
                m_lastError.clear();
                continue;
            }
        }
        QString outcome;
        const QString msg = classifyFailure(&outcome);
        post([this, msg, outcome] {
            if (m_status != Status::Closed) setStatus(Status::Failed, msg, outcome);
        });
        if (!m_onceCertFile.isEmpty()) QFile::remove(m_onceCertFile);
        t_current = nullptr;
        return;
    }

    if (!m_onceCertFile.isEmpty()) QFile::remove(m_onceCertFile); // libvncclient has read it
    m_wasConnected = true;
    const QString desktop = QString::fromUtf8(client->desktopName ? client->desktopName : "");
    // Only Macs (Screen Sharing) offer Apple's sign-in method.
    const QString system = m_offeredTypes.contains(rfbARD) ? QStringLiteral("macOS") : QString();
    post([this, desktop, system] {
        m_serverName = desktop;
        m_detectedSystem = system;
        emit frameSizeChanged();
        setStatus(Status::Connected);
    });

    bool lost = m_wayvnc && !sendWayvncEncodings(client);
    while (!m_stop && !lost) {
        drainInput(client);
        maybeResize(client);
        // libvncclient reads ahead: a whole message may already be in its
        // buffer, and WaitForMessage only looks at the socket.
        const int n = client->buffered > 0 ? 1 : WaitForMessage(client, 20000); // 20 ms
        if (n < 0) { lost = true; break; }
        if (n > 0 && !HandleRFBServerMessage(client)) { lost = true; break; }
    }

    m_client = nullptr;
    releaseSocket();
    rfbClientCleanup(client);
    m_relay.reset(); // after libvncclient closed its end, so the relay stops

    if (lost && !m_stop) {
        const QString err = m_lastError;
        post([this, err] {
            setStatus(Status::Failed, tr("The connection to %1 was lost.").arg(host())
                      + (err.isEmpty() ? QString() : QStringLiteral("\n") + err),
                      QStringLiteral("lost"));
        });
    }
    if (!m_onceCertFile.isEmpty()) QFile::remove(m_onceCertFile);
    t_current = nullptr;
}

// Connects to host:port (every address it resolves to, in turn), checking
// for Cancel while it waits. Returns a non-blocking socket with Nagle off,
// like libvncclient's own connect, or RFB_INVALID_SOCKET.
qintptr VncSession::connectSocket(const QByteArray &hostName, int port)
{
    QString error;
    const qintptr s = m_net.connect(hostName, port, m_stop, &error, kConnectTimeoutMs);
    if (s == -1 && !error.isEmpty()) m_lastError = error;
    return s;
}

// Called from the UI thread: shut the connection down so whatever the
// protocol thread is waiting for (connect, a read) returns at once.
void VncSession::abortSocket()
{
    m_net.abort();
}

// Called from the protocol thread before the socket is closed.
void VncSession::releaseSocket()
{
    m_net.release();
}

QString VncSession::classifyFailure(QString *outcome) const
{
    const QString e = m_lastError;
    if (m_stop) { *outcome = QStringLiteral("failed"); return tr("Cancelled."); }
    if (e.startsWith(QLatin1String("RSA-AES: "))) {
        *outcome = QStringLiteral("failed");
        QString why = e.mid(9);
        why[0] = why[0].toUpper();
        return why + QLatin1Char('.');
    }
    // After too many failed sign-ins, servers (TigerVNC, RealVNC, x11vnc)
    // turn every new connection away for a while, with a reason such as
    // "Too many security failures" or "Too many authentication failures".
    if (e.contains(QLatin1String("too many"), Qt::CaseInsensitive)
        || e.contains(QLatin1String("blacklist"), Qt::CaseInsensitive)) {
        *outcome = QStringLiteral("failed");
        return tr("%1 is refusing sign-ins for now, after too many failed attempts. "
                  "Wait a few minutes and try again, or restart its VNC server.").arg(host());
    }
    if (m_authFailed || m_sentRsaCredentials || e.contains(QLatin1String("auth"), Qt::CaseInsensitive)
        || e.contains(QLatin1String("password"), Qt::CaseInsensitive)) {
        *outcome = QStringLiteral("auth");
        return tr("The server did not accept the user name or password.");
    }
    if (m_certRefused) {
        *outcome = QStringLiteral("failed");
        return tr("Phosphor couldn't check the certificate of %1, so the encrypted VeNCrypt "
                  "sign-in was refused.").arg(host())
            + (e.isEmpty() ? QString() : QStringLiteral("\n(%1)").arg(e));
    }
    if (m_noCommonType || e.contains(QLatin1String("security type"), Qt::CaseInsensitive)) {
        *outcome = QStringLiteral("failed");
        QStringList names;
        for (int t : m_offeredTypes) {
            const QString n = securityTypeName(t);
            if (!names.contains(n)) names << n;
        }
        const QString list = names.isEmpty() ? e : names.join(QStringLiteral(", "));
        const QString method = m_connection.value("vnc").toMap().value("auth").toString();
        if (!method.isEmpty() && method != QLatin1String("automatic"))
            return tr("The server doesn't offer the sign-in method chosen under Advanced. It offers: %1.").arg(list);
        return tr("The server asked for a sign-in method Phosphor doesn't support. It offers: %1.").arg(list);
    }
    if (e.contains(QLatin1String("connect"), Qt::CaseInsensitive) || e.contains(QLatin1String("resolve"), Qt::CaseInsensitive)
        || e.contains(QLatin1String("timed out"), Qt::CaseInsensitive) || e.isEmpty()) {
        *outcome = QStringLiteral("unreachable");
        if (throughTunnel()) return unreachableThroughTunnel();
        return tr("Couldn't reach %1. Check that the computer is on and that a VNC server is running.").arg(host())
            + (e.isEmpty() ? QString() : QStringLiteral("\n(%1)").arg(e));
    }
    *outcome = QStringLiteral("failed");
    return e;
}

void VncSession::onLog(const QString &line, bool error)
{
    if (line.isEmpty()) return;
    if (error) m_lastError = line;
    // The server's list of sign-in methods comes next. (VeNCrypt has a list of
    // its own later on, with the same message.)
    static const QRegularExpression typeCount(QStringLiteral("^We have (\\d+) security types to read"));
    if (m_preferRsaAes && m_client && m_offeredTypes.isEmpty())
        if (const auto m = typeCount.match(line); m.hasMatch()) preferRsaAes(m_client, m.captured(1).toInt());
    // Which sign-in methods the server offered, and whether none of them was
    // one we allow (libvncclient reports both only as information).
    static const QRegularExpression offered(QStringLiteral("Received security type (\\d+)"));
    if (const auto m = offered.match(line); m.hasMatch()) m_offeredTypes.append(m.captured(1).toInt());
    static const QRegularExpression selected(QStringLiteral("Selected Security Scheme (\\d+)"));
    if (const auto m = selected.match(line); m.hasMatch()) m_selectedType = m.captured(1).toInt();
    if (line.startsWith(QLatin1String("Could not verify server certificate"))) m_certRefused = true;
#ifdef PHOSPHOR_DISTRO_PACKAGE
    // The same from a libvncclient built with GnuTLS (Debian's).
    static const QRegularExpression untrusted(QStringLiteral(
        "^(The certificate is not trusted|The certificate hasn't got a known issuer|"
        "The certificate's owner does not match|The certificate has expired|The certificate is not yet activated)"));
    if (untrusted.match(line).hasMatch()) m_certRefused = true;
#endif
    // A server that turns the connection away says why, and libvncclient
    // reports that only as information ("VNC connection failed: <reason>").
    static const QLatin1String refused("VNC connection failed: ");
    if (line.startsWith(refused)) m_lastError = line.mid(refused.size());
    if (line.startsWith(QLatin1String("Unknown authentication scheme"))) {
        m_noCommonType = true;
        m_lastError = line;
    }
    if (line.contains(QLatin1String("authentication failed"), Qt::CaseInsensitive)
        || line.contains(QLatin1String("Authentication failure"), Qt::CaseInsensitive)
        || line.contains(QLatin1String("password check failed"), Qt::CaseInsensitive))
        m_authFailed = true;
    qDebug("[vnc %s] %s", qPrintable(host()), qPrintable(line));
}

// libvncclient takes the first method in the server's list that we allow,
// before it has read the rest. So look ahead at the whole list (it's in
// libvncclient's buffer, or about to arrive), and when it has RSA-AES, take
// VeNCrypt and TLS off the methods we allow.
void VncSession::preferRsaAes(rfbClient *client, int count)
{
    char types[256];
    count = qMin(count, int(sizeof types));
    int have = qMin(count, int(client->buffered));
    std::memcpy(types, client->bufoutptr, size_t(have));
    const int buffered = have;
    while (have < count && !m_stop) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(client->sock, &rfds);
        timeval tv{0, 200 * 1000};
        if (select(int(client->sock) + 1, &rfds, nullptr, nullptr, &tv) <= 0) continue;
        const int n = int(recv(client->sock, types + buffered, count - buffered, MSG_PEEK));
        if (n <= 0) return; // hung up: libvncclient finds out next
        if (buffered + n == have) QThread::msleep(10); // nothing new yet
        have = buffered + n;
    }
    if (std::none_of(types, types + have, [](char t) { return isRsaAes(uchar(t)); })) return;
    uint32_t *out = client->clientAuthSchemes;
    for (const uint32_t *in = out; *in; ++in)
        if (*in != rfbVeNCrypt && *in != rfbTLS) *out++ = *in;
    *out = 0;
}

bool VncSession::waitForCredentials(bool needUser)
{
    {
        QMutexLocker lock(&m_credMutex);
        m_credReady = false;
        m_credCancelled = false;
        m_needUsername = needUser;
    }
    post([this] {
        setStatus(Status::Authenticating, tr("Sign in to %1").arg(host()));
        emit credentialsRequested();
    });

    QMutexLocker lock(&m_credMutex);
    while (!m_credReady && !m_credCancelled && !m_stop)
        m_credCond.wait(&m_credMutex, 200);
    return m_credReady && !m_credCancelled;
}

void VncSession::provideCredentials(const QString &username, const QString &password, bool remember)
{
    {
        QMutexLocker lock(&m_credMutex);
        if (!username.isEmpty()) m_username = username;
        m_password = password;
        m_credReady = true;
        m_credCond.wakeAll();
    }
    setStatus(Status::Connecting, tr("Signing in…"));
    if (remember)
        emit passwordToRemember(connectionId(), username, password);
}

void VncSession::cancelCredentials()
{
    {
        QMutexLocker lock(&m_credMutex);
        m_credCancelled = true;
        m_credCond.wakeAll();
    }
    stop();
}

char *VncSession::onGetPassword()
{
    if (m_password.isEmpty() || m_askedForPassword) {
        if (!waitForCredentials(false)) return strdup("");
    }
    m_askedForPassword = true;
    return strdup(m_password.toUtf8().constData());
}

void *VncSession::onGetCredential(int type)
{
    auto *cred = static_cast<rfbCredential *>(calloc(1, sizeof(rfbCredential)));
    if (type == rfbCredentialTypeUser) {
        if (m_username.isEmpty() || m_password.isEmpty() || m_askedForPassword) {
            if (!waitForCredentials(true)) { free(cred); return nullptr; }
        }
        m_askedForPassword = true;
        cred->userCredential.username = strdup(m_username.toUtf8().constData());
        cred->userCredential.password = strdup(m_password.toUtf8().constData());
        return cred;
    }
    if (type == rfbCredentialTypeX509) {
        // No client certificate. The server's certificate must come from a
        // certificate authority this computer trusts, or be the one the user
        // trusted (see trustCertificate()).
        cred->x509Credential.x509CACertFile = m_pinnedCert.isEmpty() ? nullptr : strdup(QFile::encodeName(m_pinnedCert).constData());
#ifdef PHOSPHOR_DISTRO_PACKAGE
        // GnuTLS doesn't look at the computer's authorities by itself, and
        // gives up without checking anything when it's handed none.
        if (m_pinnedCert.isEmpty())
            cred->x509Credential.x509CACertFile = strdup("/etc/ssl/certs/ca-certificates.crt");
#endif
        cred->x509Credential.x509CACrlFile = nullptr;
        cred->x509Credential.x509ClientCertFile = nullptr;
        cred->x509Credential.x509ClientKeyFile = nullptr;
        cred->x509Credential.x509CrlVerifyMode = rfbX509CrlVerifyNone;
        return cred;
    }
    free(cred);
    return nullptr;
}

bool VncSession::onMallocFramebuffer(rfbClient *client)
{
    const int w = client->width, h = client->height;
    // Called for the first time while signing in, just before libvncclient
    // sends its encodings: for wayvnc, sendWayvncEncodings() does that.
    if (!m_wayvnc && client->desktopName && qstrncmp(client->desktopName, "WayVNC", 6) == 0) {
        m_wayvnc = true;
        allowMessage(client, rfbSetEncodings, false);
        allowMessage(client, rfbFramebufferUpdateRequest, false);
    }
    {
        QMutexLocker lock(&m_frameMutex);
        m_frame = QImage(w, h, QImage::Format_RGBX8888);
        m_frame.fill(Qt::black);
        // libvncclient draws straight into our QImage's pixels.
        client->frameBuffer = m_frame.bits();
    }
    post([this, w, h] {
        m_frameSize = QSize(w, h);
        emit frameSizeChanged();
    });
    return true;
}

void VncSession::onFramebufferUpdate(int x, int y, int w, int h)
{
    m_dirty = m_dirty.united(QRect(x, y, w, h));
}

void VncSession::onFinishedUpdate()
{
    if (m_dirty.isEmpty()) return;
    const QRect dirty = m_dirty;
    m_dirty = QRect();
    emit frameUpdated(dirty); // queued to the GUI thread by the receiver
}

void VncSession::onCursorShape(int xhot, int yhot, int w, int h, int bpp)
{
    if (!m_client || !m_client->rcSource || w <= 0 || h <= 0 || bpp != 4) return;
    QImage img(w, h, QImage::Format_ARGB32);
    const quint8 *src = m_client->rcSource;
    const quint8 *mask = m_client->rcMask;
    for (int yy = 0; yy < h; ++yy) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(yy));
        for (int xx = 0; xx < w; ++xx) {
            const int i = yy * w + xx;
            const quint8 *p = src + i * 4; // R G B X (our client pixel format)
            const bool visible = mask ? mask[i] != 0 : true;
            line[xx] = visible ? qRgba(p[0], p[1], p[2], 255) : qRgba(0, 0, 0, 0);
        }
    }
    emit cursorChanged(img, xhot, yhot);
}

void VncSession::onCutText(const QByteArray &text, bool utf8)
{
    if (!m_connection.value("vnc").toMap().value("clipboard", true).toBool()) return;
    emit remoteClipboard(utf8 ? QString::fromUtf8(text) : QString::fromLatin1(text));
}

void VncSession::pointerEvent(int x, int y, int buttonMask)
{
    if (m_viewOnly || m_status != Status::Connected) return;
    QMutexLocker lock(&m_inputMutex);
    // Coalesce pure moves so a fast mouse doesn't flood the queue.
    if (!m_input.isEmpty() && m_input.last().kind == InputEvent::Pointer && m_input.last().buttons == buttonMask) {
        m_input.last().x = x;
        m_input.last().y = y;
        return;
    }
    InputEvent e{InputEvent::Pointer};
    e.x = x; e.y = y; e.buttons = buttonMask;
    m_input.enqueue(e);
}

void VncSession::keyEvent(quint32 keysym, bool down)
{
    if (m_viewOnly || m_status != Status::Connected || keysym == 0) return;
    QMutexLocker lock(&m_inputMutex);
    InputEvent e{InputEvent::Key};
    e.keysym = keysym; e.down = down;
    m_input.enqueue(e);
}

void VncSession::sendCtrlAltDel()
{
    keyEvent(0xffe3, true);  // Control_L
    keyEvent(0xffe9, true);  // Alt_L
    keyEvent(0xffff, true);  // Delete
    keyEvent(0xffff, false);
    keyEvent(0xffe9, false);
    keyEvent(0xffe3, false);
}

void VncSession::sendClipboardText(const QString &text)
{
    if (m_viewOnly || m_status != Status::Connected) return;
    if (!m_connection.value("vnc").toMap().value("clipboard", true).toBool()) return;
    QMutexLocker lock(&m_inputMutex);
    InputEvent e{InputEvent::Clipboard};
    e.text = text;
    m_input.enqueue(e);
}

void VncSession::drainInput(rfbClient *client)
{
    QQueue<InputEvent> events;
    {
        QMutexLocker lock(&m_inputMutex);
        events.swap(m_input);
    }
    for (const InputEvent &e : events) {
        switch (e.kind) {
        case InputEvent::Pointer:
            SendPointerEvent(client, e.x, e.y, e.buttons);
            break;
        case InputEvent::Key:
            SendKeyEvent(client, e.keysym, e.down ? TRUE : FALSE);
            break;
        case InputEvent::Clipboard: {
            QByteArray utf8 = e.text.toUtf8();
            if (!SendClientCutTextUTF8(client, utf8.data(), utf8.size())) {
                QByteArray latin = e.text.toLatin1();
                SendClientCutText(client, latin.data(), latin.size());
            }
            break;
        }
        }
    }
}

// ---------------------------------------------------------------- resizing

void VncSession::setViewportSize(const QSize &devicePixels, qreal devicePixelRatio)
{
    if (!m_resizeRemote) return;
    QMutexLocker lock(&m_viewMutex);
    m_viewport = devicePixels;
    m_dpr = devicePixelRatio > 0 ? devicePixelRatio : 1.0;
    m_viewportChangedAt = QDateTime::currentMSecsSinceEpoch();
}

void VncSession::maybeResize(rfbClient *client)
{
    if (!m_resizeRemote) return;
    // libvncclient keeps the server's screen layout once the server has sent
    // one (ExtendedDesktopSize). Servers that never do can't be resized:
    // their picture is scaled to fit instead.
    if ((client->screen.width == 0 || client->screen.height == 0) && !m_wayvnc) return;
    QSize viewport;
    qreal dpr = 1.0;
    qint64 changedAt = 0;
    {
        QMutexLocker lock(&m_viewMutex);
        viewport = m_viewport;
        dpr = m_dpr;
        changedAt = m_viewportChangedAt;
    }
    if (viewport.isEmpty()) return;
    // Wait until the window has stopped moving for a moment.
    if (QDateTime::currentMSecsSinceEpoch() - changedAt < 350) return;
    // In points, not Retina pixels: a remote desktop doesn't know about the
    // Mac's scale, and twice the pixels would make its text tiny. Even sizes
    // keep some servers' encoders happy.
    QSize want(qRound(viewport.width() / dpr) & ~1, qRound(viewport.height() / dpr) & ~1);
    want = want.expandedTo(QSize(320, 240)).boundedTo(QSize(8192, 8192));
    if (want == m_requested) return; // asked already (the server may have said no)
    m_requested = want;
    if (want == QSize(client->width, client->height)) return;

    // SetDesktopSize with one screen covering the desktop. Our own message:
    // libvncclient's SendExtDesktopSize leaves the screen's id, position and
    // flags uninitialised, which servers then refuse.
    rfbSetDesktopSizeMsg msg{};
    msg.type = rfbSetDesktopSize;
    msg.width = rfbClientSwap16IfLE(uint16_t(want.width()));
    msg.height = rfbClientSwap16IfLE(uint16_t(want.height()));
    msg.numberOfScreens = 1;
    rfbExtDesktopScreen screen{};
    screen.id = m_wayvnc ? 0 : client->screen.id; // as the server sent it, already in its byte order
    screen.x = 0;
    screen.y = 0;
    screen.width = msg.width;
    screen.height = msg.height;
    screen.flags = 0;
    rfbClientLog("Asking for a %dx%d desktop\n", want.width(), want.height());
    // In one piece: wayvnc misreads the message when it arrives split over
    // two TLS records (VeNCrypt), and loses track of the connection.
    char buf[sz_rfbSetDesktopSizeMsg + sz_rfbExtDesktopScreen];
    std::memcpy(buf, &msg, sz_rfbSetDesktopSizeMsg);
    std::memcpy(buf + sz_rfbSetDesktopSizeMsg, &screen, sz_rfbExtDesktopScreen);
    WriteToRFBServer(client, buf, sizeof buf);
}

// wayvnc numbers its one screen 0. libvncclient 0.9.15 (fixed after it, not
// yet released) takes a screen numbered 0 for no screen at all: it never
// learns the layout, and ignores the new size when the desktop changes, so
// the next picture doesn't fit and the session ends ("Rect too large"). So
// for wayvnc, libvncclient doesn't send its encodings (onMallocFramebuffer())
// and we send them, without ExtendedDesktopSize: wayvnc then reports a new
// size the older way (DesktopSize), which libvncclient does follow, and still
// accepts SetDesktopSize for screen 0. The same list libvncclient sends,
// minus that. Then ask for the first picture, which waited for this.
bool VncSession::sendWayvncEncodings(rfbClient *client)
{
    allowMessage(client, rfbSetEncodings, true);
    allowMessage(client, rfbFramebufferUpdateRequest, true);
    std::vector<uint32_t> encs;
    auto add = [&](uint32_t e) { encs.push_back(rfbClientSwap32IfLE(e)); };
    bool compress = false, quality = false, lastRect = false;
    const bool compressOk = client->appData.compressLevel >= 0 && client->appData.compressLevel <= 9;
    const QList<QByteArray> names = QByteArray(client->appData.encodingsString).toLower().split(' ');
    for (const QByteArray &name : names) {
        if (name == "raw") add(rfbEncodingRaw);
        else if (name == "copyrect") add(rfbEncodingCopyRect);
#if defined(LIBVNCSERVER_HAVE_LIBZ) && defined(LIBVNCSERVER_HAVE_LIBJPEG)
        else if (name == "tight") {
            add(rfbEncodingTight);
            lastRect = true;
            compress |= compressOk;
            quality |= bool(client->appData.enableJPEG);
        }
#endif
        else if (name == "hextile") add(rfbEncodingHextile);
#ifdef LIBVNCSERVER_HAVE_LIBZ
        else if (name == "zlib") { add(rfbEncodingZlib); compress |= compressOk; }
        else if (name == "zlibhex") { add(rfbEncodingZlibHex); compress |= compressOk; }
        else if (name == "trle") add(rfbEncodingTRLE);
        else if (name == "zrle") add(rfbEncodingZRLE);
        else if (name == "zywrle") { add(rfbEncodingZYWRLE); quality = true; }
#endif
        else if (name == "ultra" || name == "ultrazip") { add(rfbEncodingUltra); add(rfbEncodingUltraZip); }
        else if (name == "corre") add(rfbEncodingCoRRE);
        else if (name == "rre") add(rfbEncodingRRE);
    }
    if (compress) add(rfbEncodingCompressLevel0 + client->appData.compressLevel);
    if (quality) {
        const int q = client->appData.qualityLevel >= 0 && client->appData.qualityLevel <= 9
                          ? client->appData.qualityLevel : 5;
        add(rfbEncodingQualityLevel0 + q);
    }
    if (client->appData.useRemoteCursor) {
        add(rfbEncodingXCursor);
        add(rfbEncodingRichCursor);
        add(rfbEncodingPointerPos);
    }
    add(rfbEncodingKeyboardLedState);
    add(rfbEncodingNewFBSize);
    if (lastRect) add(rfbEncodingLastRect);
    add(rfbEncodingSupportedMessages);
    add(rfbEncodingSupportedEncodings);
    add(rfbEncodingServerIdentity);
    add(rfbEncodingXvp);
    add(rfbEncodingQemuExtendedKeyEvent);
#ifdef LIBVNCSERVER_HAVE_LIBZ
    if (client->GotXCutTextUTF8) add(rfbEncodingExtendedClipboard);
#endif

    std::vector<char> msg(sz_rfbSetEncodingsMsg + encs.size() * 4);
    auto *se = reinterpret_cast<rfbSetEncodingsMsg *>(msg.data());
    se->type = rfbSetEncodings;
    se->pad = 0;
    se->nEncodings = rfbClientSwap16IfLE(uint16_t(encs.size()));
    std::memcpy(msg.data() + sz_rfbSetEncodingsMsg, encs.data(), encs.size() * 4);
    rfbClientLog("wayvnc: following its size with DesktopSize\n");
    return WriteToRFBServer(client, msg.data(), unsigned(msg.size()))
        && SendFramebufferUpdateRequest(client, 0, 0, client->width, client->height, FALSE);
}

// ---------------------------------------------------------------- RSA-AES

bool VncSession::onRsaAes(rfbClient *client, quint32 type)
{
    VncRsaAes::Callbacks cb;
    cb.verifyServerKey = [this](const QString &fp, const QString &hash, int bits) {
        return verifyServerKey(fp, hash, bits);
    };
    cb.credentials = [this](bool needUser, QByteArray *user, QByteArray *password) {
        if (needUser) {
            if (m_username.isEmpty() || m_password.isEmpty() || m_askedForPassword)
                if (!waitForCredentials(true)) return false;
        } else if (m_password.isEmpty() || m_askedForPassword) {
            if (!waitForCredentials(false)) return false;
        }
        m_askedForPassword = true;
        *user = m_username.toUtf8();
        *password = m_password.toUtf8();
        return true;
    };
    cb.error = [](const QString &why) { rfbClientErr("%s\n", why.toUtf8().constData()); };
    m_relay.reset();
    m_sentRsaCredentials = false;
    const bool ok = VncRsaAes::authenticate(client, type, cb, &m_relay);
    m_sentRsaCredentials = ok;
    return ok;
}

QString VncSession::hostPortId() const
{
    const int port = m_connection.value("port").toInt() > 0 ? m_connection.value("port").toInt() : 5900;
    return QStringLiteral("%1:%2").arg(host().toLower()).arg(port);
}

bool VncSession::verifyServerKey(const QString &fingerprint, const QString &keyHash, int keyBits)
{
    const int port = m_connection.value("port").toInt() > 0 ? m_connection.value("port").toInt() : 5900;
    const QString id = hostPortId();
    const QJsonObject known = loadKnownKeys().value(id).toObject();
    if (known.value("sha256").toString() == keyHash) return true; // trusted before

    const int decision = askTrust({
        {"kind", QStringLiteral("vnckey")},
        {"host", host()},
        {"port", port},
        {"keyType", tr("RSA, %1 bits").arg(keyBits)},
        {"fingerprint", fingerprint},
        {"oldFingerprint", known.value("fingerprint").toString()},
        {"changed", !known.isEmpty()},
    });
    if (decision == 1) saveKnownKey(id, keyHash, fingerprint);
    return decision != 0;
}

bool VncSession::trustCertificate()
{
    const int port = m_connection.value("port").toInt() > 0 ? m_connection.value("port").toInt() : 5900;
    QString error;
    const qintptr sock = m_net.connect(connectHost(), connectPort(0, port), m_stop, &error);
    if (sock == -1) return false;
    VncCertificate::Info cert;
    const bool ok = VncCertificate::fetch(sock, m_stop, &cert, &error);
    m_net.close(sock);
    if (!ok) {
        if (!error.isEmpty()) m_lastError = error;
        return false;
    }

    const QString id = QStringLiteral("cert:") + hostPortId();
    const QJsonObject known = loadKnownKeys().value(id).toObject();
    int decision = 1;
    if (known.value("sha256").toString() != cert.fingerprint || m_pinnedCert.isEmpty()) {
        decision = askTrust({
            {"kind", QStringLiteral("vnccert")},
            {"host", host()},
            {"port", port},
            {"keyType", cert.keyType},
            {"commonName", cert.commonName},
            {"issuer", cert.issuer},
            {"fingerprint", cert.fingerprint},
            {"oldFingerprint", known.value("fingerprint").toString()},
            {"changed", !known.isEmpty() && known.value("sha256").toString() != cert.fingerprint},
        });
    }
    if (decision == 0) return false;

    // Keep the certificate where libvncclient can read it.
    const QString file = decision == 1 ? VncCertificate::fileFor(hostPortId())
                                       : VncCertificate::fileFor(hostPortId()) + QStringLiteral(".once");
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(cert.pem) != cert.pem.size() || !f.commit()) return false;
    if (decision == 1) {
        saveKnownKey(id, cert.fingerprint, cert.fingerprint, cert.name);
    } else {
        m_onceCertFile = file;
    }
    m_pinnedCert = file;
    return true;
}

int VncSession::askTrust(const QVariantMap &info)
{
    {
        QMutexLocker lock(&m_credMutex);
        m_keyAnswered = false;
        m_keyDecision = 0;
        m_credCancelled = false;
    }
    post([this, info] {
        m_certificate = info;
        m_prompt = QStringLiteral("certificate");
        setStatus(Status::Authenticating, tr("Check the identity of %1").arg(host()));
        emit certificateRequested();
    });

    QMutexLocker lock(&m_credMutex);
    while (!m_keyAnswered && !m_credCancelled && !m_stop)
        m_credCond.wait(&m_credMutex, 200);
    return m_keyAnswered ? m_keyDecision : 0;
}

void VncSession::answerCertificate(int decision)
{
    {
        QMutexLocker lock(&m_credMutex);
        m_keyDecision = qBound(0, decision, 2);
        m_keyAnswered = true;
        m_credCond.wakeAll();
    }
    if (decision == 0) { stop(); return; }
    m_prompt = QStringLiteral("credentials");
    setStatus(Status::Connecting, tr("Connecting to %1…").arg(host()));
}
