#include "RdpSession.h"
#include "KeyMap.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QtEndian>
#include <QFileInfo>
#include <QMetaObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>

#include <freerdp/channels/cliprdr.h>
#include <freerdp/channels/disp.h>
#include <freerdp/client.h>
#include <freerdp/client/channels.h>
#include <freerdp/client/cliprdr.h>
#include <freerdp/client/cmdline.h>
#include <freerdp/client/disp.h>
#include <freerdp/codec/color.h>
#include <freerdp/error.h>
#include <freerdp/event.h>
#include <freerdp/freerdp.h>
#include <freerdp/gdi/gdi.h>
#include <freerdp/graphics.h>
#include <freerdp/input.h>
#include <freerdp/settings.h>
#include <winpr/input.h>
#include <winpr/synch.h>

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <cstring>

#ifndef Q_OS_WIN
#include <sys/stat.h>
#endif

namespace {

// Our context: FreeRDP's client context plus a pointer back to the session.
struct PhContext {
    rdpClientContext common;
    RdpSession *session;
};

#ifndef Q_OS_WIN
// freerdp_new() sets the process umask to 077 and leaves it there, which would
// make every file Phosphor writes afterwards (downloads, settings, exports)
// private. Remember the real one at start-up, before any threads exist, and
// put it back after FreeRDP is done.
const mode_t kProcessUmask = [] {
    const mode_t m = umask(022);
    umask(m);
    return m;
}();
#endif

// The session whose context is being created (ClientNew runs inside
// freerdp_client_context_new, before we can store anything ourselves).
thread_local RdpSession *t_creating = nullptr;

RdpSession *self(rdpContext *c) { return c ? reinterpret_cast<PhContext *>(c)->session : nullptr; }
RdpSession *self(freerdp *i) { return i ? self(i->context) : nullptr; }

void replace(char **target, const QString &value)
{
    free(*target);
    *target = value.isEmpty() ? nullptr : strdup(value.toUtf8().constData());
}

// ---- trampolines ----

BOOL cbPreConnect(freerdp *i) { return self(i)->onPreConnect(i) ? TRUE : FALSE; }
BOOL cbPostConnect(freerdp *i) { return self(i)->onPostConnect(i) ? TRUE : FALSE; }
void cbPostDisconnect(freerdp *i) { if (auto *s = self(i)) s->onPostDisconnect(i); }
BOOL cbAuthenticate(freerdp *i, char **u, char **p, char **d, rdp_auth_reason r)
{
    return self(i)->onAuthenticate(u, p, d, int(r)) ? TRUE : FALSE;
}
DWORD cbVerifyCert(freerdp *i, const char *host, UINT16 port, const char *cn, const char *subject,
                   const char *issuer, const char *fp, DWORD flags)
{
    return self(i)->onVerifyCertificate(host, port, cn, subject, issuer, fp, flags, nullptr);
}
DWORD cbVerifyChangedCert(freerdp *i, const char *host, UINT16 port, const char *cn, const char *subject,
                          const char *issuer, const char *fp, const char *, const char *,
                          const char *oldFp, DWORD flags)
{
    return self(i)->onVerifyCertificate(host, port, cn, subject, issuer, fp, flags | VERIFY_CERT_FLAG_CHANGED, oldFp);
}
int cbLogonErrorInfo(freerdp *, UINT32, UINT32) { return 1; }
BOOL cbBeginPaint(rdpContext *c) { return self(c)->onBeginPaint() ? TRUE : FALSE; }
BOOL cbEndPaint(rdpContext *c) { return self(c)->onEndPaint() ? TRUE : FALSE; }
BOOL cbDesktopResize(rdpContext *c) { return self(c)->onDesktopResize() ? TRUE : FALSE; }
BOOL cbRemoteMonitors(rdpContext *c, UINT32 count, const MONITOR_DEF *defs)
{
    QVector<QRect> rects;
    for (UINT32 i = 0; i < count; ++i)
        rects.append(QRect(QPoint(defs[i].left, defs[i].top), QPoint(defs[i].right, defs[i].bottom)));
    self(c)->onRemoteMonitors(rects);
    return TRUE;
}

void cbChannelConnected(void *ctx, const ChannelConnectedEventArgs *e)
{
    self(static_cast<rdpContext *>(ctx))->onChannelConnected(e->name, e->pInterface);
    // Let client-common wire up the graphics pipeline, video, RAIL, …
    freerdp_client_OnChannelConnectedEventHandler(ctx, e);
}
void cbChannelDisconnected(void *ctx, const ChannelDisconnectedEventArgs *e)
{
    self(static_cast<rdpContext *>(ctx))->onChannelDisconnected(e->name, e->pInterface);
    freerdp_client_OnChannelDisconnectedEventHandler(ctx, e);
}

BOOL cbClientNew(freerdp *instance, rdpContext *context)
{
    reinterpret_cast<PhContext *>(context)->session = t_creating;
    instance->PreConnect = cbPreConnect;
    instance->PostConnect = cbPostConnect;
    instance->PostDisconnect = cbPostDisconnect;
    instance->AuthenticateEx = cbAuthenticate;
    instance->VerifyCertificateEx = cbVerifyCert;
    instance->VerifyChangedCertificateEx = cbVerifyChangedCert;
    instance->LogonErrorInfo = cbLogonErrorInfo;
    return TRUE;
}

// ---- remote mouse pointer ----

struct PhPointer {
    rdpPointer pointer;
    QImage *image;
};

BOOL ptrNew(rdpContext *context, rdpPointer *p)
{
    auto *pp = reinterpret_cast<PhPointer *>(p);
    pp->image = nullptr;
    if (p->width == 0 || p->height == 0) return TRUE;
    auto *img = new QImage(int(p->width), int(p->height), QImage::Format_ARGB32);
    if (!freerdp_image_copy_from_pointer_data(img->bits(), PIXEL_FORMAT_BGRA32, UINT32(img->bytesPerLine()), 0, 0,
                                              p->width, p->height, p->xorMaskData, p->lengthXorMask,
                                              p->andMaskData, p->lengthAndMask, p->xorBpp,
                                              context->gdi ? &context->gdi->palette : nullptr)) {
        delete img;
        return FALSE;
    }
    pp->image = img;
    return TRUE;
}
void ptrFree(rdpContext *, rdpPointer *p)
{
    auto *pp = reinterpret_cast<PhPointer *>(p);
    delete pp->image;
    pp->image = nullptr;
}
BOOL ptrSet(rdpContext *context, rdpPointer *p)
{
    auto *pp = reinterpret_cast<PhPointer *>(p);
    if (pp->image) self(context)->onPointer(*pp->image, int(p->xPos), int(p->yPos));
    return TRUE;
}
BOOL ptrSetNull(rdpContext *context)
{
    QImage blank(1, 1, QImage::Format_ARGB32);
    blank.fill(Qt::transparent);
    self(context)->onPointer(blank, 0, 0);
    return TRUE;
}
BOOL ptrSetDefault(rdpContext *context)
{
    self(context)->onPointer(QImage(), 0, 0);
    return TRUE;
}
BOOL ptrSetPosition(rdpContext *, UINT32, UINT32) { return TRUE; }

bool isAuthError(quint32 e)
{
    return e == FREERDP_ERROR_AUTHENTICATION_FAILED || e == FREERDP_ERROR_CONNECT_LOGON_FAILURE
        || e == FREERDP_ERROR_CONNECT_WRONG_PASSWORD || e == FREERDP_ERROR_CONNECT_NO_OR_MISSING_CREDENTIALS;
}

// ---- clipboard formats ----

// Standard Windows clipboard format ids.
constexpr quint32 kCfText = 1, kCfDib = 8, kCfUnicodeText = 13;
// Our id for the file list we offer; registered formats live at 0xC000 and up.
constexpr quint32 kCfFileGroup = 0xC0F1;
const char kFileGroupName[] = "FileGroupDescriptorW";
constexpr int kFileDescriptorSize = 592;
// FILEDESCRIPTORW flags and attributes
constexpr quint32 kFdAttributes = 0x4, kFdWriteTime = 0x20, kFdFileSize = 0x40, kFdProgressUi = 0x4000;
constexpr quint32 kFileAttributeDirectory = 0x10, kFileAttributeNormal = 0x80;
constexpr quint64 kFiletimeEpoch = 11644473600ULL; // seconds from 1601 to 1970

QByteArray textToUtf16(const QString &text)
{
    QString t = text;
    t.replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(QLatin1Char('\n'), QLatin1String("\r\n"));
    QByteArray out(reinterpret_cast<const char *>(t.utf16()), t.size() * 2);
    out.append(2, '\0');
    return out;
}

QString textFromClipboard(quint32 format, const quint8 *data, quint32 size)
{
    QString t;
    if (format == kCfUnicodeText) {
        const auto *u = reinterpret_cast<const char16_t *>(data);
        qsizetype n = qsizetype(size / 2);
        for (qsizetype i = 0; i < n; ++i) if (u[i] == 0) { n = i; break; }
        t = QString::fromUtf16(u, n);
    } else {
        t = QString::fromLocal8Bit(reinterpret_cast<const char *>(data), qstrnlen(reinterpret_cast<const char *>(data), size));
    }
    t.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    return t;
}

quint32 le32(const quint8 *p) { return quint32(p[0]) | quint32(p[1]) << 8 | quint32(p[2]) << 16 | quint32(p[3]) << 24; }

// CF_DIB is a BMP file without its 14-byte file header.
QImage imageFromDib(const quint8 *data, quint32 size)
{
    if (size < 40) return {};
    const quint32 headerSize = le32(data);
    const quint16 bits = quint16(data[14] | data[15] << 8);
    const quint32 compression = le32(data + 16);
    quint32 colors = le32(data + 32);
    if (colors == 0 && bits <= 8) colors = 1u << bits;
    quint32 masks = (compression == 3 /* BI_BITFIELDS */ && headerSize == 40) ? 12 : 0;
    const quint32 offset = 14 + headerSize + masks + colors * 4;
    QByteArray bmp("BM", 2);
    auto put32 = [&bmp](quint32 v) { for (int i = 0; i < 4; ++i) bmp.append(char((v >> (8 * i)) & 0xff)); };
    put32(14 + size);
    put32(0);
    put32(offset);
    bmp.append(reinterpret_cast<const char *>(data), qsizetype(size));
    return QImage::fromData(bmp, "BMP");
}

// A plain 24-bit bottom-up DIB: the variant every receiver understands.
QByteArray imageToDib(const QImage &image)
{
    const QImage img = image.convertToFormat(QImage::Format_RGB888);
    const int w = img.width(), h = img.height();
    const int stride = (w * 3 + 3) & ~3;
    QByteArray dib(40 + stride * h, '\0');
    auto *d = reinterpret_cast<quint8 *>(dib.data());
    auto put32 = [](quint8 *p, quint32 v) { for (int i = 0; i < 4; ++i) p[i] = quint8(v >> (8 * i)); };
    put32(d, 40);
    put32(d + 4, quint32(w));
    put32(d + 8, quint32(h)); // positive: bottom-up
    d[12] = 1;                // planes
    d[14] = 24;               // bits per pixel
    put32(d + 20, quint32(stride * h));
    put32(d + 24, 2835);      // 72 dpi
    put32(d + 28, 2835);
    for (int y = 0; y < h; ++y) {
        const uchar *src = img.constScanLine(h - 1 - y);
        quint8 *dst = d + 40 + y * stride;
        for (int x = 0; x < w; ++x) {
            dst[x * 3] = src[x * 3 + 2];
            dst[x * 3 + 1] = src[x * 3 + 1];
            dst[x * 3 + 2] = src[x * 3];
        }
    }
    return dib;
}

RdpSession *clipSession(CliprdrClientContext *c) { return static_cast<RdpSession *>(c->custom); }

UINT clipMonitorReady(CliprdrClientContext *c, const CLIPRDR_MONITOR_READY *)
{
    return clipSession(c)->onClipMonitorReady();
}
UINT clipServerCaps(CliprdrClientContext *c, const CLIPRDR_CAPABILITIES *caps)
{
    quint32 flags = 0;
    const BYTE *p = reinterpret_cast<const BYTE *>(caps->capabilitySets);
    for (UINT32 i = 0; p && i < caps->cCapabilitiesSets; ++i) {
        const auto *set = reinterpret_cast<const CLIPRDR_CAPABILITY_SET *>(p);
        if (set->capabilitySetType == CB_CAPSTYPE_GENERAL) {
            flags = reinterpret_cast<const CLIPRDR_GENERAL_CAPABILITY_SET *>(set)->generalFlags;
            break;
        }
        // FreeRDP hands the sets over as an array of the general set's size.
        p += sizeof(CLIPRDR_GENERAL_CAPABILITY_SET);
    }
    return clipSession(c)->onClipServerCaps(flags);
}
UINT clipServerFormatList(CliprdrClientContext *c, const CLIPRDR_FORMAT_LIST *list)
{
    QVector<quint32> ids;
    QStringList names;
    for (UINT32 i = 0; i < list->numFormats; ++i) {
        ids << list->formats[i].formatId;
        names << QString::fromUtf8(list->formats[i].formatName ? list->formats[i].formatName : "");
    }
    return clipSession(c)->onClipServerFormats(ids.constData(), names);
}
UINT clipServerFileContentsRequest(CliprdrClientContext *c, const CLIPRDR_FILE_CONTENTS_REQUEST *r)
{
    return clipSession(c)->onClipFileContentsRequest(r->streamId, r->listIndex, r->dwFlags,
                                                     (quint64(r->nPositionHigh) << 32) | r->nPositionLow,
                                                     r->cbRequested);
}
UINT clipServerFileContentsResponse(CliprdrClientContext *c, const CLIPRDR_FILE_CONTENTS_RESPONSE *r)
{
    return clipSession(c)->onClipFileContentsResponse((r->common.msgFlags & CB_RESPONSE_OK) != 0, r->streamId,
                                                      r->requestedData, r->cbRequested);
}
UINT clipServerFormatListResponse(CliprdrClientContext *, const CLIPRDR_FORMAT_LIST_RESPONSE *) { return CHANNEL_RC_OK; }
UINT clipServerDataRequest(CliprdrClientContext *c, const CLIPRDR_FORMAT_DATA_REQUEST *r)
{
    return clipSession(c)->onClipDataRequest(r->requestedFormatId);
}
UINT clipServerDataResponse(CliprdrClientContext *c, const CLIPRDR_FORMAT_DATA_RESPONSE *r)
{
    return clipSession(c)->onClipDataResponse((r->common.msgFlags & CB_RESPONSE_OK) != 0, r->requestedFormatData,
                                              r->common.dataLen);
}

} // namespace

// ============================================================================

RdpSession::RdpSession(const QVariantMap &connection, const QString &password, QObject *parent)
    : Session(connection, parent)
    , m_password(password)
{
    m_username = connection.value("username").toString().trimmed();
    m_domain = connection.value("domain").toString().trimmed();
    // DOMAIN\user (or COMPUTER\user, .\user) typed in the user name field:
    // FreeRDP sends the user name as it is, so split it as the prompt does.
    const int slash = m_username.indexOf(QLatin1Char('\\'));
    if (slash > 0 && m_domain.isEmpty()) {
        m_domain = m_username.left(slash);
        m_username = m_username.mid(slash + 1);
    }
    // The remote desktop follows the window while it fits; zoom enlarges the
    // picture, as for VNC and SPICE, so it works with every RDP server. Or,
    // as an option, the server draws everything larger (see desiredSize()).
    loadZoom(0);
    m_zoomScale = zoomScalesRemote() && m_zoom > 0 ? m_zoom : 1;
}

RdpSession::~RdpSession()
{
    stop();
    if (m_thread.joinable()) m_thread.join();
}

void RdpSession::start()
{
    if (m_thread.joinable()) m_thread.join();
    m_stop = false;
    m_wasConnected = false;
    m_passwordRejected = false;
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptCancelled = false;
        m_promptReady = false;
    }
    if (holdForTunnel()) return;
    setStatus(Status::Connecting, tr("Connecting to %1…").arg(host()));
    m_thread = std::thread([this] { run(); });
}

void RdpSession::stop()
{
    m_stop = true;
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptCancelled = true;
        m_promptCond.wakeAll();
    }
    if (rdpContext *c = m_context.load()) freerdp_abort_connect_context(c);
    if (m_status == Status::Connecting || m_status == Status::Authenticating || m_status == Status::Connected)
        setStatus(Status::Closed, {}, m_wasConnected ? QStringLiteral("completed") : QStringLiteral("failed"));
}

void RdpSession::reconnect()
{
    stop();
    if (m_thread.joinable()) m_thread.join();
    start();
}

// ---- protocol thread ----

void RdpSession::run()
{
    m_wake = CreateEvent(nullptr, TRUE, FALSE, nullptr);
    quint32 error = 0;
    bool ok = false;
    for (int attempt = 0; attempt < 5 && !m_stop; ++attempt) {
        ok = connectOnce(attempt, &error);
        if (ok || m_stop || !isAuthError(error)) break;
        // Wrong or missing password: ask again and retry with a fresh connection.
        m_passwordRejected = true;
        m_password.clear();
    }
    if (!ok && !m_stop) {
        QString outcome;
        const QString msg = describeError(error, &outcome);
        QMetaObject::invokeMethod(this, [this, msg, outcome] {
            if (m_status != Status::Closed) setStatus(Status::Failed, msg, outcome);
        }, Qt::QueuedConnection);
    }
    CloseHandle(m_wake);
    m_wake = nullptr;
}

bool RdpSession::connectOnce(int attempt, quint32 *error)
{
    Q_UNUSED(attempt)
    RDP_CLIENT_ENTRY_POINTS eps{};
    eps.Size = sizeof(RDP_CLIENT_ENTRY_POINTS_V1);
    eps.Version = RDP_CLIENT_INTERFACE_VERSION;
    eps.ContextSize = sizeof(PhContext);
    eps.ClientNew = cbClientNew;

    t_creating = this;
    rdpContext *context = freerdp_client_context_new(&eps);
    t_creating = nullptr;
#ifndef Q_OS_WIN
    umask(kProcessUmask);
#endif
    if (!context) { *error = FREERDP_ERROR_CONNECT_FAILED; return false; }
    freerdp *instance = context->instance;

    configure(context);
    if (freerdp_client_start(context) != 0) {
        *error = FREERDP_ERROR_CONNECT_FAILED;
        freerdp_client_context_free(context);
        return false;
    }
    m_context = context;

    if (!freerdp_connect(instance)) {
        *error = freerdp_get_last_error(context);
        if (*error == 0) *error = FREERDP_ERROR_CONNECT_FAILED;
        m_context = nullptr;
        freerdp_client_stop(context);
        freerdp_client_context_free(context);
        return false;
    }

    m_wasConnected = true;
    QMetaObject::invokeMethod(this, [this] {
        m_prompt = QStringLiteral("credentials");
        setStatus(Status::Connected);
    }, Qt::QueuedConnection);

    bool lost = false;
    while (!m_stop && !freerdp_shall_disconnect_context(context)) {
        HANDLE handles[MAXIMUM_WAIT_OBJECTS] = {};
        DWORD n = freerdp_get_event_handles(context, handles, MAXIMUM_WAIT_OBJECTS - 1);
        if (n == 0) { lost = true; break; }
        handles[n++] = m_wake;
        const DWORD status = WaitForMultipleObjects(n, handles, FALSE, 100);
        if (status == WAIT_FAILED) { lost = true; break; }
        ResetEvent(m_wake);
        drainInput(context);
        maybeResize();
        if (m_redrawAll.exchange(false) && context->gdi)
            copyFrame(QRect(0, 0, int(context->gdi->width), int(context->gdi->height)));
        if (!freerdp_check_event_handles(context)) {
            if (!m_stop && !freerdp_shall_disconnect_context(context)) lost = true;
            break;
        }
    }

    const quint32 last = freerdp_get_last_error(context);
    m_context = nullptr;
    freerdp_disconnect(instance);
    freerdp_client_stop(context);
    freerdp_client_context_free(context);

    if (!m_stop) {
        // The server ended the session (log off, disconnect from the remote
        // side, or the network went away).
        const bool clean = !lost && (last == 0 || last == FREERDP_ERROR_SUCCESS);
        const QString detail = last ? QString::fromUtf8(freerdp_get_last_error_string(last)) : QString();
        QMetaObject::invokeMethod(this, [this, clean, detail] {
            if (m_status == Status::Closed) return;
            if (clean)
                setStatus(Status::Closed, tr("The remote session ended."), QStringLiteral("completed"));
            else
                setStatus(Status::Failed, tr("The connection to %1 was lost.").arg(host())
                          + (detail.isEmpty() ? QString() : QStringLiteral("\n(%1)").arg(detail)),
                          QStringLiteral("lost"));
        }, Qt::QueuedConnection);
    }
    *error = 0;
    return true;
}

QSize RdpSession::desiredSize(int *scale) const
{
    const QVariantMap rdp = m_connection.value("rdp").toMap();
    const QString res = rdp.value("resolution").toString();
    const bool retina = rdp.value("retina", true).toBool();
    QSize size;
    qreal dpr = 1.0;
    {
        QMutexLocker lock(&m_viewMutex);
        dpr = m_dpr;
        size = m_viewport;
    }
    const QRegularExpression fixed(QStringLiteral("^(\\d+)x(\\d+)$"));
    const auto m = fixed.match(res);
    if (m.hasMatch()) {
        size = QSize(m.captured(1).toInt(), m.captured(2).toInt());
        *scale = 100;
    } else {
        if (size.isEmpty()) size = QSize(qRound(1600 * dpr), qRound(1000 * dpr));
        if (!retina) size = QSize(qRound(size.width() / dpr), qRound(size.height() / dpr));
        // At the Mac's full Retina resolution the server draws at 200%, so
        // everything is its usual size, only sharp. Zoom drawn by the server
        // multiplies that.
        qreal zoom = 1;
        {
            QMutexLocker lock(&m_viewMutex);
            zoom = m_zoomScale;
        }
        *scale = qBound(100, qRound((retina ? dpr : 1.0) * zoom * 100), 500);
    }
    // The protocol wants an even width, and 200…8192 pixels each way.
    int w = qBound(200, size.width(), 8192) & ~1;
    int h = qBound(200, size.height(), 8192);
    return QSize(w, h);
}

void RdpSession::configure(rdpContext *context)
{
    rdpSettings *s = context->settings;
    const QVariantMap rdp = m_connection.value("rdp").toMap();

    // Our own folder for FreeRDP's state, e.g. the trusted-certificate store.
    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/rdp");
    QDir().mkpath(configDir);
    freerdp_settings_set_string(s, FreeRDP_ConfigPath, configDir.toUtf8().constData());
    freerdp_settings_set_bool(s, FreeRDP_UseCommonStdioCallbacks, FALSE);

    freerdp_settings_set_string(s, FreeRDP_ServerHostname, host().toUtf8().constData());
    const int port = m_connection.value("port").toInt();
    freerdp_settings_set_uint32(s, FreeRDP_ServerPort, port > 0 ? UINT32(port) : 3389);
    // Through a jump host: our tunnel is a SOCKS proxy, so FreeRDP still
    // names the real computer (for its certificate and for Kerberos).
    if (throughTunnel()) {
        freerdp_settings_set_uint32(s, FreeRDP_ProxyType, PROXY_TYPE_SOCKS);
        freerdp_settings_set_string(s, FreeRDP_ProxyHostname, "127.0.0.1");
        freerdp_settings_set_uint16(s, FreeRDP_ProxyPort, UINT16(connectPort(0, 0)));
    }
    const QString client = QSysInfo::machineHostName().section(QLatin1Char('.'), 0, 0).left(15);
    if (!client.isEmpty()) freerdp_settings_set_string(s, FreeRDP_ClientHostname, client.toUtf8().constData());

    if (!m_username.isEmpty()) freerdp_settings_set_string(s, FreeRDP_Username, m_username.toUtf8().constData());
    if (!m_domain.isEmpty()) freerdp_settings_set_string(s, FreeRDP_Domain, m_domain.toUtf8().constData());
    if (!m_password.isEmpty() && !m_passwordRejected)
        freerdp_settings_set_string(s, FreeRDP_Password, m_password.toUtf8().constData());

    // Size and scale
    int scale = 100;
    const QSize size = desiredSize(&scale);
    m_requested = size;
    m_previousWidth = size.width();
    // Several monitors: each the size of the window, side by side, the
    // first one primary. The desktop spans them all.
    const int monitors = wantedMonitors();
    freerdp_settings_set_uint32(s, FreeRDP_DesktopWidth, UINT32(size.width() * monitors));
    freerdp_settings_set_uint32(s, FreeRDP_DesktopHeight, UINT32(size.height()));
#ifdef PHOSPHOR_DISTRO_PACKAGE
    // With Debian 13's FreeRDP (3.15), announcing this to xrdp ends in
    // "Timeout waiting for activation"; only ask when it's needed.
    freerdp_settings_set_bool(s, FreeRDP_SupportMonitorLayoutPdu, monitors > 1 ? TRUE : FALSE);
#else
    freerdp_settings_set_bool(s, FreeRDP_SupportMonitorLayoutPdu, TRUE);
#endif
    if (monitors > 1) {
        freerdp_settings_set_bool(s, FreeRDP_UseMultimon, TRUE);
        freerdp_settings_set_bool(s, FreeRDP_ForceMultimon, TRUE);
        freerdp_settings_set_bool(s, FreeRDP_HasMonitorAttributes, TRUE);
        freerdp_settings_set_pointer_len(s, FreeRDP_MonitorDefArray, nullptr, size_t(monitors));
        for (int i = 0; i < monitors; ++i) {
            auto *m = static_cast<rdpMonitor *>(freerdp_settings_get_pointer_array_writable(s, FreeRDP_MonitorDefArray, size_t(i)));
            if (!m) break;
            m->x = i * size.width();
            m->y = 0;
            m->width = size.width();
            m->height = size.height();
            m->is_primary = i == 0 ? 1 : 0;
            m->orig_screen = UINT32(i);
            m->attributes.desktopScaleFactor = UINT32(scale);
            m->attributes.deviceScaleFactor = 100;
        }
        freerdp_settings_set_uint32(s, FreeRDP_MonitorCount, UINT32(monitors));
    }
    freerdp_settings_set_uint32(s, FreeRDP_DesktopScaleFactor, UINT32(scale));
    freerdp_settings_set_uint32(s, FreeRDP_DeviceScaleFactor, 100);
    freerdp_settings_set_uint32(s, FreeRDP_ColorDepth, 32);
    freerdp_settings_set_uint32(s, FreeRDP_OsMajorType, OSMAJORTYPE_MACINTOSH);
    freerdp_settings_set_uint32(s, FreeRDP_OsMinorType, OSMINORTYPE_UNSPECIFIED);

    // Security: "negotiate" lets the server pick; GNOME remote login needs
    // NLA first and RDSTLS for the hand-over to your own session.
    const QString sec = rdp.value("security").toString();
    const bool any = sec.isEmpty() || sec == QLatin1String("negotiate");
    // Always negotiate, offering only the chosen layer, like the Microsoft client.
    // Skipping negotiation for a fixed choice is refused by many servers.
    freerdp_settings_set_bool(s, FreeRDP_NegotiateSecurityLayer, TRUE);
    freerdp_settings_set_bool(s, FreeRDP_NlaSecurity, (any || sec == QLatin1String("nla")) ? TRUE : FALSE);
    freerdp_settings_set_bool(s, FreeRDP_TlsSecurity, (any || sec == QLatin1String("tls")) ? TRUE : FALSE);
    freerdp_settings_set_bool(s, FreeRDP_RdpSecurity, (any || sec == QLatin1String("rdp")) ? TRUE : FALSE);
    // Never offered up front: Windows picks RDSTLS when it's offered, and then
    // refuses a typed password (RDSTLS expects a one-time redirection cookie).
    // FreeRDP turns it on by itself for a redirect that carries one, which is
    // GNOME remote login's hand-over.
    freerdp_settings_set_bool(s, FreeRDP_RdstlsSecurity, FALSE);
    freerdp_settings_set_bool(s, FreeRDP_ExtSecurity, FALSE);
    freerdp_settings_set_bool(s, FreeRDP_IgnoreCertificate, FALSE);
    freerdp_settings_set_bool(s, FreeRDP_AutoAcceptCertificate, FALSE);

    // Graphics: GFX pipeline with H.264/AVC444, RemoteFX as fallback
    const bool gfx = rdp.value("gfx", true).toBool();
    freerdp_settings_set_bool(s, FreeRDP_SupportGraphicsPipeline, gfx ? TRUE : FALSE);
    freerdp_settings_set_bool(s, FreeRDP_GfxH264, gfx ? TRUE : FALSE);
    freerdp_settings_set_bool(s, FreeRDP_GfxAVC444, gfx ? TRUE : FALSE);
    freerdp_settings_set_bool(s, FreeRDP_GfxAVC444v2, gfx ? TRUE : FALSE);
    freerdp_settings_set_bool(s, FreeRDP_RemoteFxCodec, TRUE);
    freerdp_settings_set_bool(s, FreeRDP_FastPathOutput, TRUE);
    freerdp_set_connection_type(s, CONNECTION_TYPE_LAN);

    // Channels
    const bool followWindow = !QRegularExpression(QStringLiteral("^\\d+x\\d+$")).match(rdp.value("resolution").toString()).hasMatch();
    freerdp_settings_set_bool(s, FreeRDP_SupportDynamicChannels, TRUE);
    freerdp_settings_set_bool(s, FreeRDP_SupportDisplayControl, followWindow ? TRUE : FALSE);
    freerdp_settings_set_bool(s, FreeRDP_DynamicResolutionUpdate, followWindow ? TRUE : FALSE);
    freerdp_settings_set_bool(s, FreeRDP_RedirectClipboard, clipboardEnabled() ? TRUE : FALSE);
    freerdp_settings_set_bool(s, FreeRDP_AudioPlayback, rdp.value("audio", true).toBool() ? TRUE : FALSE);
    freerdp_settings_set_bool(s, FreeRDP_AudioCapture, rdp.value("microphone").toBool() ? TRUE : FALSE);

    // Printers: every printer this computer knows, the default one marked
    // as such; the remote session prints to them as to its own.
    if (rdp.value("printers").toBool()) {
        freerdp_settings_set_bool(s, FreeRDP_RedirectPrinters, TRUE);
        const char *params[] = {"printer"};
        freerdp_client_add_device_channel(s, 1, params);
    }

    const QString folder = rdp.value("sharedFolder").toString();
    if (!folder.isEmpty() && QFileInfo(folder).isDir()) {
        const QByteArray name = QFileInfo(folder).fileName().toUtf8();
        const QByteArray path = folder.toUtf8();
        const char *params[] = {"drive", name.constData(), path.constData()};
        freerdp_client_add_device_channel(s, 3, params);
    }

    // Remote Desktop Gateway
    const QString gateway = rdp.value("gateway").toString().trimmed();
    if (!gateway.isEmpty()) {
        const QString gwHost = gateway.section(QLatin1Char(':'), 0, 0);
        const int gwPort = gateway.section(QLatin1Char(':'), 1, 1).toInt();
        freerdp_settings_set_bool(s, FreeRDP_GatewayEnabled, TRUE);
        freerdp_settings_set_string(s, FreeRDP_GatewayHostname, gwHost.toUtf8().constData());
        freerdp_settings_set_uint32(s, FreeRDP_GatewayPort, gwPort > 0 ? UINT32(gwPort) : 443);
        freerdp_settings_set_uint32(s, FreeRDP_GatewayUsageMethod, TSC_PROXY_MODE_DIRECT);
        const QString gwUser = rdp.value("gatewayUser").toString();
        freerdp_settings_set_bool(s, FreeRDP_GatewayUseSameCredentials, gwUser.isEmpty() ? TRUE : FALSE);
        if (!gwUser.isEmpty()) freerdp_settings_set_string(s, FreeRDP_GatewayUsername, gwUser.toUtf8().constData());
    }
}

bool RdpSession::onPreConnect(freerdp *instance)
{
    PubSub_SubscribeChannelConnected(instance->context->pubSub, cbChannelConnected);
    PubSub_SubscribeChannelDisconnected(instance->context->pubSub, cbChannelDisconnected);
    return true;
}

bool RdpSession::onPostConnect(freerdp *instance)
{
    if (!gdi_init(instance, PIXEL_FORMAT_BGRX32)) return false;

    rdpPointer pointer{};
    pointer.size = sizeof(PhPointer);
    pointer.New = ptrNew;
    pointer.Free = ptrFree;
    pointer.Set = ptrSet;
    pointer.SetNull = ptrSetNull;
    pointer.SetDefault = ptrSetDefault;
    pointer.SetPosition = ptrSetPosition;
    graphics_register_pointer(instance->context->graphics, &pointer);

    rdpUpdate *update = instance->context->update;
    update->BeginPaint = cbBeginPaint;
    update->EndPaint = cbEndPaint;
    update->DesktopResize = cbDesktopResize;
    update->RemoteMonitors = cbRemoteMonitors;

    rdpGdi *gdi = instance->context->gdi;
    copyFrame(QRect(0, 0, int(gdi->width), int(gdi->height)));
    return true;
}

void RdpSession::onPostDisconnect(freerdp *instance)
{
    PubSub_UnsubscribeChannelConnected(instance->context->pubSub, cbChannelConnected);
    PubSub_UnsubscribeChannelDisconnected(instance->context->pubSub, cbChannelDisconnected);
    m_disp = nullptr;
    m_dispReady = false;
    gdi_free(instance);
}

void RdpSession::onChannelConnected(const char *name, void *iface)
{
    if (name && strcmp(name, CLIPRDR_SVC_CHANNEL_NAME) == 0) {
        auto *clip = static_cast<CliprdrClientContext *>(iface);
        clip->custom = this;
        clip->MonitorReady = clipMonitorReady;
        clip->ServerCapabilities = clipServerCaps;
        clip->ServerFormatList = clipServerFormatList;
        clip->ServerFormatListResponse = clipServerFormatListResponse;
        clip->ServerFormatDataRequest = clipServerDataRequest;
        clip->ServerFormatDataResponse = clipServerDataResponse;
        clip->ServerFileContentsRequest = clipServerFileContentsRequest;
        clip->ServerFileContentsResponse = clipServerFileContentsResponse;
        QMutexLocker lock(&m_clipMutex);
        m_clip = clip;
        m_clipReady = false;
        return;
    }
    if (name && strcmp(name, DISP_DVC_CHANNEL_NAME) == 0) {
        m_disp = static_cast<DispClientContext *>(iface);
        m_disp->custom = this;
        m_disp->DisplayControlCaps = [](DispClientContext *disp, UINT32, UINT32, UINT32) -> UINT {
            auto *s = static_cast<RdpSession *>(disp->custom);
            s->m_dispReady = true;
            s->m_requested = QSize(); // force sending the current window size
            return CHANNEL_RC_OK;
        };
    }
}

void RdpSession::onChannelDisconnected(const char *name, void *)
{
    if (name && strcmp(name, CLIPRDR_SVC_CHANNEL_NAME) == 0) {
        QMutexLocker lock(&m_clipMutex);
        if (m_fetch.active) finishFetch(tr("The connection closed."));
        m_serveFile.close();
        m_serveIndex = -1;
        m_clip = nullptr;
        m_clipReady = false;
        m_serverFileClip = false;
        return;
    }
    if (name && strcmp(name, DISP_DVC_CHANNEL_NAME) == 0) {
        m_disp = nullptr;
        m_dispReady = false;
    }
}

bool RdpSession::onBeginPaint()
{
    rdpContext *c = m_context.load();
    if (!c || !c->gdi) return true;
    HGDI_WND hwnd = c->gdi->primary->hdc->hwnd;
    hwnd->invalid->null = TRUE;
    hwnd->ninvalid = 0;
    return true;
}

bool RdpSession::onEndPaint()
{
    rdpContext *c = m_context.load();
    if (!c || !c->gdi) return true;
    HGDI_WND hwnd = c->gdi->primary->hdc->hwnd;
    if (hwnd->invalid->null) return true;
    copyFrame(QRect(hwnd->invalid->x, hwnd->invalid->y, hwnd->invalid->w, hwnd->invalid->h));
    return true;
}

bool RdpSession::onDesktopResize()
{
    rdpContext *c = m_context.load();
    if (!c || !c->gdi) return true;
    if (!gdi_resize(c->gdi, freerdp_settings_get_uint32(c->settings, FreeRDP_DesktopWidth),
                    freerdp_settings_get_uint32(c->settings, FreeRDP_DesktopHeight)))
        return false;
    copyFrame(QRect(0, 0, int(c->gdi->width), int(c->gdi->height)));
    return true;
}

int RdpSession::wantedMonitors() const
{
    return qBound(1, m_connection.value("rdp").toMap().value("monitors").toInt(), 4);
}

// The part of the remote desktop the window shows: the monitor the user
// picked, from the server's own layout; or, from a server that doesn't send
// one, from the layout we asked for, if the desktop has that size. Else
// the whole desktop.
QRect RdpSession::shownMonitor(int w, int h)
{
    const QRect desktop(0, 0, w, h);
    QVector<QRect> monitors;
    if (m_serverMonitors.size() > 1) {
        // Monitor coordinates can be negative (left of the primary); the
        // desktop picture starts at the top-left one.
        int left = INT_MAX, top = INT_MAX;
        for (const QRect &r : m_serverMonitors) { left = qMin(left, r.left()); top = qMin(top, r.top()); }
        for (const QRect &r : m_serverMonitors) {
            const QRect m = r.translated(-left, -top).intersected(desktop);
            if (!m.isEmpty()) monitors.append(m);
        }
        std::sort(monitors.begin(), monitors.end(), [](const QRect &a, const QRect &b) {
            return a.left() != b.left() ? a.left() < b.left() : a.top() < b.top();
        });
    } else {
        const int n = wantedMonitors();
        // The size just asked for, or (while the server catches up) the one before.
        if (n > 1 && w % n == 0 && (w / n == m_requested.width() || w / n == m_previousWidth))
            for (int i = 0; i < n; ++i) monitors.append(QRect(i * w / n, 0, w / n, h));
    }
    if (monitors.size() < 2) monitors = {desktop};

    if (monitors.size() != m_shownCount) {
        m_shownCount = int(monitors.size());
        const int count = m_shownCount;
        QMetaObject::invokeMethod(this, [this, count] {
            m_displayCount = count;
            if (m_currentDisplay >= count) {
                m_currentDisplay = 0;
                m_wantDisplay = 0;
            }
            emit displaysChanged();
        }, Qt::QueuedConnection);
    }
    const int pick = m_wantDisplay.load();
    return monitors.value(pick >= 0 && pick < monitors.size() ? pick : 0);
}

void RdpSession::copyFrame(const QRect &dirtyIn)
{
    rdpContext *c = m_context.load();
    rdpGdi *gdi = c ? c->gdi : nullptr;
    if (!gdi || !gdi->primary_buffer) return;
    const int w = int(gdi->width), h = int(gdi->height);
    bool resized = false;
    QRect dirty;
    QSize shownSize;
    {
        QMutexLocker lock(&m_frameMutex);
        const QRect shown = shownMonitor(w, h);
        m_offsetX = shown.left();
        m_offsetY = shown.top();
        dirty = dirtyIn.intersected(shown);
        shownSize = shown.size();
        if (m_frame.size() != shownSize) {
            m_frame = QImage(shownSize, QImage::Format_RGB32);
            dirty = shown;
            resized = true;
        }
        if (dirty.isEmpty()) return;
        // FreeRDP draws BGRX, which is QImage::Format_RGB32 in memory.
        const int bytes = dirty.width() * 4;
        for (int y = dirty.top(); y <= dirty.bottom(); ++y) {
            const uchar *src = gdi->primary_buffer + size_t(y) * gdi->stride + size_t(dirty.left()) * 4;
            memcpy(m_frame.scanLine(y - shown.top()) + (dirty.left() - shown.left()) * 4, src, size_t(bytes));
        }
        dirty.translate(-shown.topLeft());
    }
    if (resized) {
        QMetaObject::invokeMethod(this, [this, shownSize] {
            m_frameSize = shownSize;
            emit frameSizeChanged();
        }, Qt::QueuedConnection);
    }
    emit frameUpdated(dirty); // queued to the GUI thread by the receiver
}

void RdpSession::onRemoteMonitors(const QVector<QRect> &monitors)
{
    {
        QMutexLocker lock(&m_frameMutex);
        m_serverMonitors = monitors;
    }
    m_redrawAll = true;
}

void RdpSession::setCurrentDisplay(int index)
{
    if (index < 0 || index >= m_displayCount || index == m_currentDisplay) return;
    m_currentDisplay = index;
    m_wantDisplay = index;
    m_redrawAll = true;
    emit displaysChanged();
    if (m_wake) SetEvent(m_wake);
}

void RdpSession::onPointer(const QImage &image, int hotX, int hotY)
{
    QImage img = image;
    qreal dpr = 1.0;
    {
        QMutexLocker lock(&m_viewMutex);
        dpr = m_dpr;
    }
    // The remote pointer comes in remote pixels; show it at the same size
    // as the remote screen is drawn.
    const bool retina = m_connection.value("rdp").toMap().value("retina", true).toBool();
    if (!img.isNull() && retina && dpr > 1.0) {
        img.setDevicePixelRatio(dpr);
        hotX = qRound(hotX / dpr);
        hotY = qRound(hotY / dpr);
    }
    emit cursorChanged(img, hotX, hotY);
}

// ---- sign-in and certificates ----

bool RdpSession::waitForCredentials()
{
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptReady = false;
        m_promptCancelled = false;
    }
    QMetaObject::invokeMethod(this, [this] {
        m_prompt = QStringLiteral("credentials");
        setStatus(Status::Authenticating, m_passwordRejected ? tr("The user name or password was not accepted.")
                                                             : tr("Sign in to %1").arg(host()));
        emit credentialsRequested();
    }, Qt::QueuedConnection);

    QMutexLocker lock(&m_promptMutex);
    while (!m_promptReady && !m_promptCancelled && !m_stop)
        m_promptCond.wait(&m_promptMutex, 200);
    return m_promptReady && !m_promptCancelled;
}

bool RdpSession::onAuthenticate(char **username, char **password, char **domain, int reason)
{
    // Only passwords: not a smart card's or security key's PIN.
#ifdef PHOSPHOR_DISTRO_PACKAGE
    // Debian 13's FreeRDP doesn't know AUTH_FIDO_PIN yet.
    if (reason == AUTH_SMARTCARD_PIN) return false;
#else
    if (reason == AUTH_SMARTCARD_PIN || reason == AUTH_FIDO_PIN) return false;
#endif
    const bool gateway = reason == GW_AUTH_HTTP || reason == GW_AUTH_RDG || reason == GW_AUTH_RPC;

    if (m_password.isEmpty() || m_passwordRejected) {
        if (!waitForCredentials()) return false;
        m_passwordRejected = false;
    }
    if (gateway) {
        const QString gwUser = m_connection.value("rdp").toMap().value("gatewayUser").toString();
        replace(username, gwUser.isEmpty() ? m_username : gwUser);
    } else {
        replace(username, m_username);
    }
    replace(domain, m_domain);
    replace(password, m_password);
    QMetaObject::invokeMethod(this, [this] { setStatus(Status::Connecting, tr("Signing in…")); }, Qt::QueuedConnection);
    return true;
}

void RdpSession::provideCredentials(const QString &username, const QString &password, bool remember)
{
    {
        QMutexLocker lock(&m_promptMutex);
        QString user = username.trimmed();
        if (!user.isEmpty()) {
            // DOMAIN\user is split; user@domain (UPN) is sent as typed.
            const int slash = user.indexOf(QLatin1Char('\\'));
            if (slash > 0) { m_domain = user.left(slash); m_username = user.mid(slash + 1); }
            else m_username = user;
        }
        m_password = password;
        m_promptReady = true;
        m_promptCond.wakeAll();
    }
    setStatus(Status::Connecting, tr("Signing in…"));
    if (remember)
        emit passwordToRemember(connectionId(), username.trimmed(), password);
}

void RdpSession::cancelCredentials()
{
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptCancelled = true;
        m_promptCond.wakeAll();
    }
    stop();
}

quint32 RdpSession::onVerifyCertificate(const char *certHost, quint16 port, const char *commonName,
                                        const char *subject, const char *issuer, const char *fingerprint,
                                        quint32 flags, const char *oldFingerprint)
{
    if (m_connection.value("rdp").toMap().value("ignoreCert").toBool())
        return 2; // the user chose to skip the check for this connection

    QVariantMap info{
        {"host", QString::fromUtf8(certHost ? certHost : "")},
        {"port", port},
        {"commonName", QString::fromUtf8(commonName ? commonName : "")},
        {"subject", QString::fromUtf8(subject ? subject : "")},
        {"issuer", QString::fromUtf8(issuer ? issuer : "")},
        {"fingerprint", QString::fromUtf8(fingerprint ? fingerprint : "")},
        {"oldFingerprint", QString::fromUtf8(oldFingerprint ? oldFingerprint : "")},
        // FreeRDP also takes the "changed" path for a first connection whose
        // name doesn't match; it's only a real change if we trusted one before.
        {"changed", bool(flags & VERIFY_CERT_FLAG_CHANGED) && oldFingerprint && *oldFingerprint},
        {"redirect", bool(flags & VERIFY_CERT_FLAG_REDIRECT)},
        {"gateway", bool(flags & VERIFY_CERT_FLAG_GATEWAY)},
        {"mismatch", bool(flags & VERIFY_CERT_FLAG_MISMATCH)},
    };
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptReady = false;
        m_promptCancelled = false;
        m_certDecision = 0;
    }
    QMetaObject::invokeMethod(this, [this, info] {
        m_certificate = info;
        m_prompt = QStringLiteral("certificate");
        setStatus(Status::Authenticating, tr("Check the identity of %1").arg(host()));
        emit certificateRequested();
    }, Qt::QueuedConnection);

    QMutexLocker lock(&m_promptMutex);
    while (!m_promptReady && !m_promptCancelled && !m_stop)
        m_promptCond.wait(&m_promptMutex, 200);
    return (m_promptReady && !m_promptCancelled) ? quint32(m_certDecision) : 0;
}

void RdpSession::answerCertificate(int decision)
{
    {
        QMutexLocker lock(&m_promptMutex);
        m_certDecision = qBound(0, decision, 2);
        m_promptReady = true;
        m_promptCond.wakeAll();
    }
    if (decision == 0) { stop(); return; }
    m_prompt = QStringLiteral("credentials");
    setStatus(Status::Connecting, tr("Connecting to %1…").arg(host()));
}

QString RdpSession::describeError(quint32 e, QString *outcome) const
{
    const QString detail = QString::fromUtf8(freerdp_get_last_error_string(e));
    *outcome = QStringLiteral("failed");
    if (isAuthError(e)) {
        *outcome = QStringLiteral("auth");
        return tr("The server did not accept the user name or password.");
    }
    if (e == FREERDP_ERROR_CONNECT_ACCOUNT_LOCKED_OUT)
        return tr("This account is locked. Ask the administrator of %1 to unlock it.").arg(host());
    if (e == FREERDP_ERROR_CONNECT_PASSWORD_EXPIRED || e == FREERDP_ERROR_CONNECT_PASSWORD_CERTAINLY_EXPIRED)
        return tr("The password has expired. Change it on the computer itself first.");
    if (e == FREERDP_ERROR_CONNECT_ACCOUNT_RESTRICTION)
        return tr("This account isn't allowed to sign in remotely right now.");
    if (e == FREERDP_ERROR_CONNECT_CANCELLED)
        return tr("Cancelled.");
    if (e == FREERDP_ERROR_DNS_NAME_NOT_FOUND) {
        *outcome = QStringLiteral("unreachable");
        if (throughTunnel()) return unreachableThroughTunnel();
        return tr("Couldn't find %1. Check the name or use its IP address.").arg(host());
    }
    if (e == FREERDP_ERROR_CONNECT_FAILED || e == FREERDP_ERROR_CONNECT_TRANSPORT_FAILED) {
        *outcome = QStringLiteral("unreachable");
        if (throughTunnel()) return unreachableThroughTunnel();
        return tr("Couldn't reach %1. Check that the computer is on and that Remote Desktop is enabled.").arg(host())
            + QStringLiteral("\n(%1)").arg(detail);
    }
    if (e == FREERDP_ERROR_SECURITY_NEGO_CONNECT_FAILED || e == FREERDP_ERROR_TLS_CONNECT_FAILED)
        return tr("Couldn't agree on a secure connection with %1. Try another “Security” setting for this connection.").arg(host())
            + QStringLiteral("\n(%1)").arg(detail);
    if (e == FREERDP_ERROR_SERVER_DENIED_CONNECTION)
        return tr("%1 refused the connection.").arg(host());
    return detail.isEmpty() ? tr("Couldn't connect to %1.").arg(host()) : detail;
}

// ---- input (UI thread → queue → protocol thread) ----

void RdpSession::pointerEvent(int x, int y, int mask)
{
    if (m_viewOnly || m_status != Status::Connected) return;
    // In desktop coordinates: the shown monitor may not be the first.
    const quint16 px = quint16(qMax(0, x + m_offsetX.load())), py = quint16(qMax(0, y + m_offsetY.load()));
    QMutexLocker lock(&m_inputMutex);
    auto push = [&](quint16 flags) {
        InputEvent e{InputEvent::Mouse};
        e.flags = flags; e.x = px; e.y = py;
        m_input.enqueue(e);
    };
    // Wheel: the view sends "click" bits like VNC (8/16 vertical, 32/64 horizontal).
    if (mask & 8) push(PTR_FLAGS_WHEEL | 0x0078);
    if (mask & 16) push(PTR_FLAGS_WHEEL | PTR_FLAGS_WHEEL_NEGATIVE | 0x0088);
    if (mask & 32) push(PTR_FLAGS_HWHEEL | PTR_FLAGS_WHEEL_NEGATIVE | 0x0088);
    if (mask & 64) push(PTR_FLAGS_HWHEEL | 0x0078);
    if (mask & (8 | 16 | 32 | 64)) { if (m_wake) SetEvent(m_wake); return; }

    const int buttons = mask & 7;
    const int changed = buttons ^ m_lastButtons;
    if (changed == 0) {
        // Coalesce moves so a fast mouse doesn't flood the queue.
        if (!m_input.isEmpty() && m_input.last().kind == InputEvent::Mouse && m_input.last().flags == PTR_FLAGS_MOVE) {
            m_input.last().x = px;
            m_input.last().y = py;
        } else {
            push(PTR_FLAGS_MOVE);
        }
    } else {
        if (changed & 1) push(PTR_FLAGS_BUTTON1 | ((buttons & 1) ? PTR_FLAGS_DOWN : 0));
        if (changed & 4) push(PTR_FLAGS_BUTTON2 | ((buttons & 4) ? PTR_FLAGS_DOWN : 0));
        if (changed & 2) push(PTR_FLAGS_BUTTON3 | ((buttons & 2) ? PTR_FLAGS_DOWN : 0));
    }
    m_lastButtons = buttons;
    if (m_wake) SetEvent(m_wake);
}

void RdpSession::keyEventEx(quint32 keysym, quint32 nativeScanCode, quint32 nativeVirtualKey,
                            const QString &text, bool down)
{
    Q_UNUSED(keysym)
    if (m_viewOnly || m_status != Status::Connected) return;
    // RDP sends physical keys (scancodes); the remote keyboard layout decides
    // which character they make.
    const DWORD scancode = KeyMap::pcScancode(nativeScanCode, nativeVirtualKey);
    QMutexLocker lock(&m_inputMutex);
    if (scancode != 0) {
        InputEvent e{InputEvent::Key};
        e.scancode = scancode;
        e.down = down;
        m_input.enqueue(e);
    } else if (!text.isEmpty()) {
        // No physical key we know: send the character itself.
        InputEvent e{InputEvent::Unicode};
        e.scancode = text.at(0).unicode();
        e.down = down;
        m_input.enqueue(e);
    }
    if (m_wake) SetEvent(m_wake);
}

void RdpSession::sendCtrlAltDel()
{
    if (m_viewOnly || m_status != Status::Connected) return;
    QMutexLocker lock(&m_inputMutex);
    for (const quint32 sc : {0x1Du, 0x38u, 0x153u}) {
        InputEvent e{InputEvent::Key};
        e.scancode = sc; e.down = true;
        m_input.enqueue(e);
    }
    for (const quint32 sc : {0x153u, 0x38u, 0x1Du}) {
        InputEvent e{InputEvent::Key};
        e.scancode = sc; e.down = false;
        m_input.enqueue(e);
    }
    if (m_wake) SetEvent(m_wake);
}

bool RdpSession::zoomScalesRemote() const
{
    // An option, and not with a fixed resolution: that's zoomed as a picture.
    static const QRegularExpression fixed(QStringLiteral("^\\d+x\\d+$"));
    const QVariantMap rdp = m_connection.value("rdp").toMap();
    return rdp.value("zoom").toString() == QLatin1String("remote") && !fixed.match(rdp.value("resolution").toString()).hasMatch();
}

void RdpSession::zoomChanged()
{
    if (!zoomScalesRemote()) return;
    {
        QMutexLocker lock(&m_viewMutex);
        m_zoomScale = m_zoom > 0 ? m_zoom : 1;
        m_viewportChangedAt = QDateTime::currentMSecsSinceEpoch();
    }
    if (m_wake) SetEvent(m_wake);
}

qreal RdpSession::pixelRatio() const
{
    // A fixed resolution is shown as it is; one that follows the window at
    // full Retina resolution has dpr remote pixels to a point.
    static const QRegularExpression fixed(QStringLiteral("^\\d+x\\d+$"));
    const QVariantMap rdp = m_connection.value("rdp").toMap();
    if (fixed.match(rdp.value("resolution").toString()).hasMatch() || !rdp.value("retina", true).toBool()) return 1.0;
    QMutexLocker lock(&m_viewMutex);
    return m_dpr;
}

void RdpSession::setViewportSize(const QSize &devicePixels, qreal devicePixelRatio)
{
    {
        QMutexLocker lock(&m_viewMutex);
        m_viewport = devicePixels;
        m_dpr = devicePixelRatio > 0 ? devicePixelRatio : 1.0;
        m_viewportChangedAt = QDateTime::currentMSecsSinceEpoch();
    }
    if (m_wake) SetEvent(m_wake);
}

void RdpSession::drainInput(rdpContext *context)
{
    announceClipboard();
    startFetch();
    QQueue<InputEvent> events;
    {
        QMutexLocker lock(&m_inputMutex);
        events.swap(m_input);
    }
    rdpInput *input = context->input;
    for (const InputEvent &e : events) {
        switch (e.kind) {
        case InputEvent::Mouse:
            freerdp_input_send_mouse_event(input, e.flags, e.x, e.y);
            break;
        case InputEvent::Key:
            freerdp_input_send_keyboard_event_ex(input, e.down ? TRUE : FALSE, FALSE, e.scancode);
            break;
        case InputEvent::Unicode:
            freerdp_input_send_unicode_keyboard_event(input, e.down ? 0 : KBD_FLAGS_RELEASE, quint16(e.scancode));
            break;
        }
    }
}

void RdpSession::maybeResize()
{
    if (!m_disp || !m_dispReady) return;
    qint64 changedAt = 0;
    {
        QMutexLocker lock(&m_viewMutex);
        changedAt = m_viewportChangedAt;
    }
    // Wait until the window has stopped moving for a moment.
    if (QDateTime::currentMSecsSinceEpoch() - changedAt < 350) return;
    int scale = 100;
    const QSize want = desiredSize(&scale);
    if (want == m_requested && scale == m_requestedScale) return;
    m_previousWidth = m_requested.width();
    m_requested = want;
    m_requestedScale = scale;

    const int monitors = wantedMonitors();
    DISPLAY_CONTROL_MONITOR_LAYOUT layouts[4]{};
    for (int i = 0; i < monitors; ++i) {
        DISPLAY_CONTROL_MONITOR_LAYOUT &layout = layouts[i];
        layout.Flags = i == 0 ? DISPLAY_CONTROL_MONITOR_PRIMARY : 0;
        layout.Left = i * want.width();
        layout.Top = 0;
        layout.Width = UINT32(want.width());
        layout.Height = UINT32(want.height());
        layout.DesktopScaleFactor = UINT32(scale);
        layout.DeviceScaleFactor = 100;
    }
    m_disp->SendMonitorLayout(m_disp, UINT32(monitors), layouts);
}

// ---- clipboard ----

bool RdpSession::clipboardEnabled() const
{
    return m_connection.value("rdp").toMap().value("clipboard", true).toBool();
}

void RdpSession::sendClipboardText(const QString &text)
{
    if (!clipboardEnabled() || m_status != Status::Connected) return;
    {
        QMutexLocker lock(&m_clipMutex);
        // The server's own text coming back (we put it on the Mac clipboard): nothing new.
        if (text == m_lastRemoteText || (text == m_clipText && m_clipImage.isNull())) return;
        m_clipText = text;
        m_clipImage = QImage();
        m_clipFiles.clear();
        m_clipFilePaths.clear();
        m_clipPending = true;
    }
    if (m_wake) SetEvent(m_wake);
}

void RdpSession::sendClipboardImage(const QImage &image)
{
    if (!clipboardEnabled() || m_status != Status::Connected || image.isNull()) return;
    {
        QMutexLocker lock(&m_clipMutex);
        if (m_clipText.isEmpty() && image == m_clipImage) return;
        m_clipText.clear();
        m_clipImage = image;
        m_clipFiles.clear();
        m_clipFilePaths.clear();
        m_clipPending = true;
    }
    if (m_wake) SetEvent(m_wake);
}

void RdpSession::announceClipboard()
{
    CliprdrClientContext *clip = nullptr;
    CLIPRDR_FORMAT formats[2] = {};
    UINT32 count = 0;
    char fileGroupName[sizeof(kFileGroupName)];
    memcpy(fileGroupName, kFileGroupName, sizeof(kFileGroupName));
    {
        QMutexLocker lock(&m_clipMutex);
        if (!m_clipPending || !m_clip || !m_clipReady) return;
        m_clipPending = false;
        clip = m_clip;
        if (!m_clipFiles.isEmpty()) {
            formats[count].formatId = kCfFileGroup;
            formats[count++].formatName = fileGroupName;
        } else if (!m_clipText.isEmpty()) {
            formats[count++].formatId = kCfUnicodeText;
            formats[count++].formatId = kCfText;
        } else if (!m_clipImage.isNull()) {
            formats[count++].formatId = kCfDib;
        }
    }
    CLIPRDR_FORMAT_LIST list{};
    list.common.msgType = CB_FORMAT_LIST;
    list.numFormats = count;
    list.formats = formats;
    if (clip->ClientFormatList(clip, &list) != CHANNEL_RC_OK) qWarning("rdp: couldn't offer the clipboard");
}

unsigned RdpSession::onClipMonitorReady()
{
    CliprdrClientContext *clip;
    {
        QMutexLocker lock(&m_clipMutex);
        clip = m_clip;
        if (!clip) return CHANNEL_RC_OK;
    }
    CLIPRDR_GENERAL_CAPABILITY_SET general{};
    general.capabilitySetType = CB_CAPSTYPE_GENERAL;
    general.capabilitySetLength = CB_CAPSTYPE_GENERAL_LEN;
    general.version = CB_CAPS_VERSION_2;
    // Files go as streams: the names only, never paths on this computer.
    general.generalFlags = CB_USE_LONG_FORMAT_NAMES | CB_STREAM_FILECLIP_ENABLED | CB_FILECLIP_NO_FILE_PATHS
                         | CB_HUGE_FILE_SUPPORT_ENABLED;
    CLIPRDR_CAPABILITIES caps{};
    caps.common.msgType = CB_CLIP_CAPS;
    caps.cCapabilitiesSets = 1;
    caps.capabilitySets = reinterpret_cast<CLIPRDR_CAPABILITY_SET *>(&general);
    UINT rc = clip->ClientCapabilities(clip, &caps);
    if (rc != CHANNEL_RC_OK) return rc;

    // The protocol wants a format list right after Monitor Ready, even an empty one.
    {
        QMutexLocker lock(&m_clipMutex);
        m_clipReady = true;
        m_clipPending = true;
    }
    if (m_wake) SetEvent(m_wake);
    return CHANNEL_RC_OK;
}

unsigned RdpSession::onClipServerFormats(const quint32 *ids, const QStringList &names)
{
    const int count = int(names.size());
    quint32 fileGroup = 0;
    for (int i = 0; i < count; ++i)
        if (names[i] == QLatin1String(kFileGroupName)) fileGroup = ids[i];
    CliprdrClientContext *clip;
    {
        QMutexLocker lock(&m_clipMutex);
        clip = m_clip;
        if (!clip) return CHANNEL_RC_OK;
        // The server owns the clipboard now; our offer is gone.
        m_clipText.clear();
        m_clipImage = QImage();
        m_clipFiles.clear();
        m_clipFilePaths.clear();
        m_remoteFileFormat = 0;
        m_remoteFiles.clear();
    }
    CLIPRDR_FORMAT_LIST_RESPONSE ack{};
    ack.common.msgType = CB_FORMAT_LIST_RESPONSE;
    ack.common.msgFlags = CB_RESPONSE_OK;
    UINT rc = clip->ClientFormatListResponse(clip, &ack);
    if (rc != CHANNEL_RC_OK) return rc;

    auto has = [&](quint32 id) { return std::find(ids, ids + count, id) != ids + count; };
    const quint32 want = (fileGroup && m_serverFileClip) ? fileGroup
                       : has(kCfUnicodeText) ? kCfUnicodeText
                       : has(kCfText)        ? kCfText
                       : has(kCfDib)         ? kCfDib
                                             : 0;
    if (!want) return CHANNEL_RC_OK;
    {
        QMutexLocker lock(&m_clipMutex);
        m_clipAsked = want;
        if (want == fileGroup) m_remoteFileFormat = fileGroup;
    }
    CLIPRDR_FORMAT_DATA_REQUEST request{};
    request.common.msgType = CB_FORMAT_DATA_REQUEST;
    request.requestedFormatId = want;
    return clip->ClientFormatDataRequest(clip, &request);
}

unsigned RdpSession::onClipDataRequest(quint32 format)
{
    CliprdrClientContext *clip;
    QByteArray data;
    {
        QMutexLocker lock(&m_clipMutex);
        clip = m_clip;
        if (!clip) return CHANNEL_RC_OK;
        if (format == kCfUnicodeText && !m_clipText.isEmpty()) data = textToUtf16(m_clipText);
        else if (format == kCfText && !m_clipText.isEmpty()) {
            QString t = m_clipText;
            data = t.replace(QLatin1Char('\n'), QLatin1String("\r\n")).toLocal8Bit();
            data.append('\0');
        } else if (format == kCfDib && !m_clipImage.isNull()) data = imageToDib(m_clipImage);
        else if (format == kCfFileGroup && !m_clipFiles.isEmpty()) {
            // FILEGROUPDESCRIPTORW: a count, then one FILEDESCRIPTORW per file or folder.
            data.resize(4 + m_clipFiles.size() * kFileDescriptorSize, '\0');
            auto put32 = [&](int at, quint32 v) { qToLittleEndian(v, data.data() + at); };
            put32(0, quint32(m_clipFiles.size()));
            for (int i = 0; i < m_clipFiles.size(); ++i) {
                const ClipFile &f = m_clipFiles[i];
                const int at = 4 + i * kFileDescriptorSize;
                put32(at, kFdAttributes | kFdWriteTime | kFdFileSize | kFdProgressUi);
                put32(at + 36, f.dir ? kFileAttributeDirectory : kFileAttributeNormal);
                const quint64 ft = (quint64(qMax<qint64>(0, f.mtime)) + kFiletimeEpoch) * 10000000ULL;
                qToLittleEndian(ft, data.data() + at + 56);
                put32(at + 64, quint32(f.size >> 32));
                put32(at + 68, quint32(f.size & 0xFFFFFFFF));
                const QString name = f.name.left(259);
                for (int c = 0; c < name.size(); ++c)
                    qToLittleEndian(quint16(name[c].unicode()), data.data() + at + 72 + 2 * c);
            }
        }
    }
    CLIPRDR_FORMAT_DATA_RESPONSE response{};
    response.common.msgType = CB_FORMAT_DATA_RESPONSE;
    response.common.msgFlags = data.isEmpty() ? CB_RESPONSE_FAIL : CB_RESPONSE_OK;
    response.common.dataLen = UINT32(data.size());
    response.requestedFormatData = reinterpret_cast<const BYTE *>(data.constData());
    return clip->ClientFormatDataResponse(clip, &response);
}

unsigned RdpSession::onClipDataResponse(bool ok, const quint8 *data, quint32 size)
{
    quint32 format;
    {
        QMutexLocker lock(&m_clipMutex);
        format = m_clipAsked;
        m_clipAsked = 0;
    }
    if (!ok || !data || size == 0 || !format) return CHANNEL_RC_OK;
    bool files = false;
    {
        QMutexLocker lock(&m_clipMutex);
        files = format == m_remoteFileFormat;
    }
    if (files) {
        // The server's file list; fetched when the user switches away to paste.
        if (size < 4) return CHANNEL_RC_OK;
        const quint32 n = qFromLittleEndian<quint32>(data);
        if (quint64(size) < 4 + quint64(n) * kFileDescriptorSize) return CHANNEL_RC_OK;
        QVector<ClipFile> list;
        for (quint32 i = 0; i < n; ++i) {
            const quint8 *d = data + 4 + i * kFileDescriptorSize;
            ClipFile f;
            const quint32 flags = qFromLittleEndian<quint32>(d);
            f.dir = (qFromLittleEndian<quint32>(d + 36) & kFileAttributeDirectory) != 0;
            f.size = (flags & kFdFileSize) ? (quint64(qFromLittleEndian<quint32>(d + 64)) << 32 | qFromLittleEndian<quint32>(d + 68))
                                           : quint64(-1); // unknown: asked for before fetching
            QString name;
            for (int c = 0; c < 260; ++c) {
                const quint16 ch = qFromLittleEndian<quint16>(d + 72 + 2 * c);
                if (!ch) break;
                name += QChar(ch);
            }
            // Only plain relative names: nothing that climbs out of the folder.
            name.replace(QLatin1Char('\\'), QLatin1Char('/'));
            const QStringList parts = name.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            if (parts.isEmpty() || parts.contains(QStringLiteral("..")) || parts.contains(QStringLiteral(".")) || name.contains(QLatin1Char(':')))
                continue;
            f.name = parts.join(QLatin1Char('/'));
            list << f;
        }
        QMutexLocker lock(&m_clipMutex);
        m_remoteFiles = list;
        m_lastFetched.clear();
        return CHANNEL_RC_OK;
    }
    if (format == kCfDib) {
        const QImage image = imageFromDib(data, size);
        if (image.isNull()) return CHANNEL_RC_OK;
        QMetaObject::invokeMethod(this, [this, image] { emit remoteClipboardImage(image); }, Qt::QueuedConnection);
    } else {
        const QString text = textFromClipboard(format, data, size);
        {
            QMutexLocker lock(&m_clipMutex);
            m_lastRemoteText = text;
        }
        QMetaObject::invokeMethod(this, [this, text] { emit remoteClipboard(text); }, Qt::QueuedConnection);
    }
    return CHANNEL_RC_OK;
}

// ---- files on the clipboard ----

bool RdpSession::acceptsFiles() const
{
    return clipboardEnabled() && m_status == Status::Connected && m_serverFileClip && !m_viewOnly;
}

unsigned RdpSession::onClipServerCaps(quint32 generalFlags)
{
    m_serverFileClip = (generalFlags & CB_STREAM_FILECLIP_ENABLED) != 0;
    return CHANNEL_RC_OK;
}

void RdpSession::sendClipboardFiles(const QStringList &paths)
{
    if (!acceptsFiles() || paths.isEmpty()) return;
    QVector<ClipFile> list;
    auto add = [&](const QFileInfo &info, const QString &name) {
        ClipFile f;
        f.path = info.absoluteFilePath();
        f.name = name;
        f.dir = info.isDir();
        f.size = f.dir ? 0 : quint64(info.size());
        f.mtime = info.lastModified().toSecsSinceEpoch();
        list << f;
    };
    for (const QString &p : paths) {
        const QFileInfo top(p);
        if (!top.exists()) continue;
        add(top, top.fileName());
        if (!top.isDir()) continue;
        QDirIterator it(p, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const QFileInfo info = it.fileInfo();
            if (info.isSymLink() && !info.exists()) continue;
            QString rel = top.fileName() + QLatin1Char('/') + QDir(p).relativeFilePath(info.absoluteFilePath());
            add(info, rel.replace(QLatin1Char('/'), QLatin1Char('\\')));
        }
    }
    if (list.isEmpty()) return;
    {
        QMutexLocker lock(&m_clipMutex);
        // Files we fetched from the server ourselves, coming back: nothing new.
        if (paths == m_lastFetched || paths == m_clipFilePaths) return;
        m_clipFiles = list;
        m_clipFilePaths = paths;
        m_clipText.clear();
        m_clipImage = QImage();
        m_serveFile.close();
        m_serveIndex = -1;
        m_clipPending = true;
    }
    if (m_wake) SetEvent(m_wake);
}

void RdpSession::dropFiles(const QStringList &paths)
{
    if (!acceptsFiles()) {
        emit fileNotice(tr("%1 doesn't accept files over the clipboard.").arg(host()), 1, true);
        return;
    }
    {
        QMutexLocker lock(&m_clipMutex);
        m_clipFilePaths.clear(); // offer them again even if they were copied before
    }
    sendClipboardFiles(paths);
    const QString what = paths.size() == 1 ? QFileInfo(paths.first()).fileName() : tr("%n items", nullptr, int(paths.size()));
    emit fileNotice(tr("Ready to paste in a folder on %1 (Ctrl+V): %2").arg(host(), what), 1, true);
}

unsigned RdpSession::onClipFileContentsRequest(quint32 streamId, quint32 listIndex, quint32 flags, quint64 position,
                                               quint32 requested)
{
    CliprdrClientContext *clip;
    QByteArray data;
    bool ok = false;
    {
        QMutexLocker lock(&m_clipMutex);
        clip = m_clip;
        if (!clip) return CHANNEL_RC_OK;
        if (listIndex < quint32(m_clipFiles.size())) {
            const ClipFile &f = m_clipFiles[int(listIndex)];
            if (flags & FILECONTENTS_SIZE) {
                data.resize(8);
                qToLittleEndian(quint64(f.size), data.data());
                ok = true;
            } else if ((flags & FILECONTENTS_RANGE) && !f.dir) {
                if (m_serveIndex != int(listIndex)) {
                    m_serveFile.close();
                    m_serveFile.setFileName(f.path);
                    m_serveIndex = m_serveFile.open(QIODevice::ReadOnly) ? int(listIndex) : -1;
                }
                if (m_serveIndex == int(listIndex) && m_serveFile.seek(qint64(position))) {
                    data = m_serveFile.read(qMin<qint64>(requested, 8 * 1024 * 1024));
                    ok = true;
                    if (position + quint64(data.size()) >= f.size) {
                        m_serveFile.close();
                        m_serveIndex = -1;
                        const bool last = int(listIndex) == m_clipFiles.size() - 1 || [&] {
                            for (int i = int(listIndex) + 1; i < m_clipFiles.size(); ++i)
                                if (!m_clipFiles[i].dir) return false;
                            return true;
                        }();
                        if (last) {
                            const QString what = m_clipFilePaths.size() == 1 ? QFileInfo(m_clipFilePaths.first()).fileName()
                                                                             : tr("%n items", nullptr, int(m_clipFilePaths.size()));
                            QMetaObject::invokeMethod(this, [this, what] {
                                emit fileNotice(tr("Copied %1 to %2.").arg(what, host()), 1, true);
                            }, Qt::QueuedConnection);
                        }
                    }
                }
            }
        }
    }
    CLIPRDR_FILE_CONTENTS_RESPONSE response{};
    response.common.msgType = CB_FILECONTENTS_RESPONSE;
    response.common.msgFlags = ok ? CB_RESPONSE_OK : CB_RESPONSE_FAIL;
    response.common.dataLen = UINT32(4 + data.size());
    response.streamId = streamId;
    response.cbRequested = UINT32(data.size());
    response.requestedData = reinterpret_cast<const BYTE *>(data.constData());
    return clip->ClientFileContentsResponse(clip, &response);
}

void RdpSession::viewDeactivated()
{
    // Files copied on the remote side come over now, when the user may want
    // to paste them here; copying and pasting there costs nothing.
    QMutexLocker lock(&m_clipMutex);
    if (m_remoteFiles.isEmpty() || m_fetch.active || !m_lastFetched.isEmpty()) return;
    m_remoteFilesWanted = true;
    if (m_wake) SetEvent(m_wake);
}

void RdpSession::startFetch()
{
    QMutexLocker lock(&m_clipMutex);
    if (!m_remoteFilesWanted || !m_clip) return;
    m_remoteFilesWanted = false;
    if (m_remoteFiles.isEmpty() || m_fetch.active) return;

    quint64 total = 0;
    for (const ClipFile &f : m_remoteFiles)
        if (!f.dir && f.size != quint64(-1)) total += f.size;
    // A fresh folder per copy, under the app's own temporary folder; older ones go.
    const QString base = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/Phosphor clipboard");
    QDir(base).removeRecursively();
    m_fetch.done = m_fetch.position = 0;
    m_fetch.lastNotice = 0;
    m_fetch.folder = base + QLatin1Char('/') + QString::number(QDateTime::currentMSecsSinceEpoch());
    if (!QDir().mkpath(m_fetch.folder)) { finishFetch(tr("Couldn't make a folder for the files.")); return; }
    m_fetch.active = true;
    m_fetch.total = total;
    m_fetch.index = -1;
    const QString what = m_remoteFiles.size() == 1 ? m_remoteFiles.first().name : tr("%n items", nullptr, int(m_remoteFiles.size()));
    QMetaObject::invokeMethod(this, [this, what] {
        emit fileNotice(tr("Copying %1 from %2…").arg(what, host()), 0, false);
    }, Qt::QueuedConnection);
    fetchNext();
}

// Asks for the next piece: the rest of the current file, or the next file.
void RdpSession::fetchNext()
{
    if (!m_fetch.active || !m_clip) return;
    // Current file finished?
    if (m_fetch.index >= 0 && m_fetch.out.isOpen()) {
        const ClipFile &f = m_remoteFiles[m_fetch.index];
        if (f.size != quint64(-1) && m_fetch.position < f.size) goto request;
        m_fetch.out.close();
    }
    for (;;) {
        ++m_fetch.index;
        if (m_fetch.index >= m_remoteFiles.size()) { finishFetch({}); return; }
        const ClipFile &f = m_remoteFiles[m_fetch.index];
        const QString local = m_fetch.folder + QLatin1Char('/') + f.name;
        if (f.dir) { QDir().mkpath(local); continue; }
        QDir().mkpath(QFileInfo(local).absolutePath());
        m_fetch.out.setFileName(local);
        if (!m_fetch.out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            finishFetch(tr("Couldn't write %1.").arg(f.name));
            return;
        }
        m_fetch.position = 0;
        if (f.size == 0) { m_fetch.out.close(); continue; }
        break;
    }
request:
    {
        const ClipFile &f = m_remoteFiles[m_fetch.index];
        CLIPRDR_FILE_CONTENTS_REQUEST request{};
        request.common.msgType = CB_FILECONTENTS_REQUEST;
        request.streamId = ++m_fetch.stream;
        request.listIndex = UINT32(m_fetch.index);
        if (f.size == quint64(-1)) {
            request.dwFlags = FILECONTENTS_SIZE;
            request.cbRequested = 8;
        } else {
            request.dwFlags = FILECONTENTS_RANGE;
            request.nPositionLow = UINT32(m_fetch.position & 0xFFFFFFFF);
            request.nPositionHigh = UINT32(m_fetch.position >> 32);
            request.cbRequested = UINT32(qMin<quint64>(f.size - m_fetch.position, 1024 * 1024));
        }
        if (m_clip->ClientFileContentsRequest(m_clip, &request) != CHANNEL_RC_OK)
            finishFetch(tr("%1 stopped sending the files.").arg(host()));
    }
}

unsigned RdpSession::onClipFileContentsResponse(bool ok, quint32 streamId, const quint8 *data, quint32 size)
{
    QMutexLocker lock(&m_clipMutex);
    if (!m_fetch.active || streamId != m_fetch.stream) return CHANNEL_RC_OK;
    if (!ok) { finishFetch(tr("%1 couldn't send %2.").arg(host(), m_remoteFiles[m_fetch.index].name)); return CHANNEL_RC_OK; }
    ClipFile &f = m_remoteFiles[m_fetch.index];
    if (f.size == quint64(-1)) {
        if (size < 8) { finishFetch(tr("%1 couldn't send %2.").arg(host(), f.name)); return CHANNEL_RC_OK; }
        f.size = qFromLittleEndian<quint64>(data);
        m_fetch.total += f.size;
        if (f.size == 0) m_fetch.position = 0; // empty: closed in fetchNext
    } else {
        if (size == 0) { finishFetch(tr("%1 couldn't send %2.").arg(host(), f.name)); return CHANNEL_RC_OK; }
        if (m_fetch.out.write(reinterpret_cast<const char *>(data), size) != qint64(size)) {
            finishFetch(tr("Couldn't write %1 (is the disk full?).").arg(f.name));
            return CHANNEL_RC_OK;
        }
        m_fetch.position += size;
        m_fetch.done += size;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - m_fetch.lastNotice > 250 && m_fetch.total > 0) {
            m_fetch.lastNotice = now;
            const qreal progress = qreal(m_fetch.done) / qreal(m_fetch.total);
            const QString what = m_remoteFiles.size() == 1 ? m_remoteFiles.first().name : tr("%n items", nullptr, int(m_remoteFiles.size()));
            QMetaObject::invokeMethod(this, [this, what, progress] {
                emit fileNotice(tr("Copying %1 from %2…").arg(what, host()), progress, false);
            }, Qt::QueuedConnection);
        }
    }
    fetchNext();
    return CHANNEL_RC_OK;
}

// Ends the fetch: on success the top-level items go on this computer's clipboard.
void RdpSession::finishFetch(const QString &error)
{
    if (m_fetch.out.isOpen()) {
        m_fetch.out.close();
        if (!error.isEmpty()) m_fetch.out.remove();
    }
    m_fetch.active = false;
    if (!error.isEmpty()) {
        QDir(m_fetch.folder).removeRecursively();
        QMetaObject::invokeMethod(this, [this, error] { emit fileNotice(error, 1, true); }, Qt::QueuedConnection);
        return;
    }
    QStringList top;
    for (const ClipFile &f : m_remoteFiles)
        if (!f.name.contains(QLatin1Char('/'))) top << m_fetch.folder + QLatin1Char('/') + f.name;
    m_lastFetched = top;
    const QString what = m_remoteFiles.size() == 1 ? m_remoteFiles.first().name : tr("%n items", nullptr, int(top.size()));
    QMetaObject::invokeMethod(this, [this, top, what] {
        emit remoteClipboardFiles(top);
#if defined(Q_OS_MACOS)
        emit fileNotice(tr("Ready to paste in Finder (⌘V): %1").arg(what), 1, true);
#elif defined(Q_OS_WIN)
        emit fileNotice(tr("Ready to paste in File Explorer (Ctrl+V): %1").arg(what), 1, true);
#else
        emit fileNotice(tr("Ready to paste in your file manager (Ctrl+V): %1").arg(what), 1, true);
#endif
    }, Qt::QueuedConnection);
}
