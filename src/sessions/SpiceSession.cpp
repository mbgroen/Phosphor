#include "SpiceSession.h"

#include "KeyMap.h"
#include "SessionAudio.h"
#include "SpiceLoop.h"
#include "VncCertificate.h"
#include "core/AbortableSocket.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QMutex>
#include <QPointer>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVector>

// GLib uses "signals" as a name, which Qt defines as a macro.
#pragma push_macro("signals")
#undef signals
#include <spice-client.h>
#include <spice/vd_agent.h>
#pragma pop_macro("signals")

#include <cstring>
#include <thread>

namespace {

SpiceClientSession *self(gpointer data) { return static_cast<SpiceClientSession *>(data); }

void channelNew(SpiceSession *, SpiceChannel *channel, gpointer data) { self(data)->onChannelNew(channel); }
void channelEvent(SpiceChannel *channel, SpiceChannelEvent event, gpointer data) { self(data)->onChannelEvent(channel, event); }
void primaryCreate(SpiceChannel *channel, gint format, gint width, gint height, gint stride, gint, gpointer imgdata, gpointer data)
{
    self(data)->onPrimaryCreate(channel, format, width, height, stride, imgdata);
}
void primaryDestroy(SpiceChannel *channel, gpointer data) { self(data)->onPrimaryDestroy(channel); }
void invalidate(SpiceChannel *channel, gint x, gint y, gint w, gint h, gpointer data) { self(data)->onInvalidate(channel, x, y, w, h); }
void monitorsNotify(GObject *channel, GParamSpec *, gpointer data) { self(data)->onMonitors(SPICE_CHANNEL(channel)); }
void playbackStart(SpicePlaybackChannel *, gint format, gint channels, gint rate, gpointer data) { self(data)->onPlaybackStart(format, channels, rate); }
void playbackData(SpicePlaybackChannel *, gpointer bytes, gint size, gpointer data) { self(data)->onPlaybackData(bytes, size); }
void playbackStop(SpicePlaybackChannel *, gpointer data) { self(data)->onPlaybackStop(); }
void playbackDelay(SpicePlaybackChannel *, gpointer data) { self(data)->onPlaybackDelay(); }
void playbackMute(GObject *, GParamSpec *, gpointer data) { self(data)->onPlaybackMute(); }
void recordStart(SpiceRecordChannel *, gint format, gint channels, gint rate, gpointer data) { self(data)->onRecordStart(format, channels, rate); }
void recordStop(SpiceRecordChannel *, gpointer data) { self(data)->onRecordStop(); }
void cursorNotify(GObject *channel, GParamSpec *, gpointer data) { self(data)->onCursor(SPICE_CHANNEL(channel)); }
void cursorHide(SpiceChannel *, gpointer data) { self(data)->onCursorHide(); }
void agentNotify(GObject *, GParamSpec *, gpointer data) { self(data)->onAgentChanged(); }
void mouseModeNotify(GObject *, GParamSpec *, gpointer data) { self(data)->onMouseModeChanged(); }
void nameNotify(GObject *, GParamSpec *, gpointer data) { self(data)->onNameChanged(); }
gboolean clipboardGrab(SpiceMainChannel *, guint selection, guint32 *types, guint32 ntypes, gpointer data)
{
    return self(data)->onClipboardGrab(selection, types, ntypes);
}
void clipboardData(SpiceMainChannel *, guint selection, guint type, gpointer bytes, guint size, gpointer data)
{
    self(data)->onClipboardData(selection, type, bytes, size);
}
gboolean clipboardRequest(SpiceMainChannel *, guint selection, guint type, gpointer data)
{
    return self(data)->onClipboardRequest(selection, type);
}

// Our button bits (as in VNC: 1 left, 2 middle, 4 right, 8 wheel up,
// 16 wheel down) and SPICE's button numbers.
constexpr struct { int bit; int button; } kButtons[] = {
    {1, SPICE_MOUSE_BUTTON_LEFT}, {2, SPICE_MOUSE_BUTTON_MIDDLE}, {4, SPICE_MOUSE_BUTTON_RIGHT},
    {8, SPICE_MOUSE_BUTTON_UP}, {16, SPICE_MOUSE_BUTTON_DOWN},
};

// Certificates the user trusted, by host:TLS port.
QString knownCertificatesFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/spice-known-certificates.json");
}

QJsonObject loadKnownCertificates()
{
    QFile f(knownCertificatesFile());
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

void saveKnownCertificate(const QString &id, const QJsonObject &entry)
{
    static QMutex mutex;
    QMutexLocker lock(&mutex);
    QJsonObject all = loadKnownCertificates();
    all.insert(id, entry);
    QDir().mkpath(QFileInfo(knownCertificatesFile()).absolutePath());
    QSaveFile f(knownCertificatesFile());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(all).toJson());
        f.commit();
    }
}

} // namespace

SpiceClientSession::SpiceClientSession(const QVariantMap &connection, const QString &password, QObject *parent)
    : Session(connection, parent)
    , m_password(password)
{
    m_viewOnly = option("viewOnly", false);
    m_audio = new SessionAudio(this);
    loadZoom(0);
}

SpiceClientSession::~SpiceClientSession()
{
    m_stopping = true;
    if (m_fetchStop) *m_fetchStop = true;
    m_audio->stopRecording();
    SpiceLoop::runAndWait([this] { close(); });
}

int SpiceClientSession::wantedMonitors() const
{
    return qBound(1, m_connection.value("spice").toMap().value("monitors").toInt(), 4);
}

QByteArray SpiceClientSession::spiceHost() const
{
    const QString address = m_connection.value("spice").toMap().value("address").toString();
    return throughTunnel() ? connectHost() : (address.isEmpty() ? host() : address).toUtf8();
}

int SpiceClientSession::tlsConnectPort() const
{
    const int tlsPort = m_connection.value("spice").toMap().value("tlsPort").toInt();
    return tlsPort > 0 ? connectPort(1, tlsPort) : 0;
}

QString SpiceClientSession::certificateId() const
{
    const int tlsPort = m_connection.value("spice").toMap().value("tlsPort").toInt();
    return QStringLiteral("%1:%2").arg(host().toLower()).arg(tlsPort);
}

bool SpiceClientSession::option(const char *key, bool fallback) const
{
    const QVariantMap o = m_connection.value("spice").toMap();
    const QString k = QString::fromLatin1(key);
    return o.contains(k) ? o.value(k).toBool() : fallback;
}

void SpiceClientSession::start()
{
    m_stopping = false;
    if (holdForTunnel()) return;
    m_certAsked = false;
    m_pinnedKey = QByteArray::fromBase64(
        loadKnownCertificates().value(certificateId()).toObject().value("publicKey").toString().toLatin1());
    setStatus(Status::Connecting, tr("Connecting to %1…").arg(host()));
    SpiceLoop::run([this] { open(); });
}

void SpiceClientSession::stop()
{
    m_stopping = true;
    if (m_fetchStop) *m_fetchStop = true;
    m_audio->stopRecording();
    m_audio->stopPlayback();
    SpiceLoop::run([this] { close(); });
    if (m_status == Status::Connecting || m_status == Status::Authenticating || m_status == Status::Connected)
        setStatus(Status::Closed, {}, m_wasConnected ? QStringLiteral("completed") : QStringLiteral("failed"));
}

void SpiceClientSession::reconnect()
{
    m_stopping = true;
    SpiceLoop::runAndWait([this] { close(); });
    start();
}

void SpiceClientSession::provideCredentials(const QString &username, const QString &password, bool remember)
{
    Q_UNUSED(username)
    m_password = password;
    if (remember && !m_connection.value("transient").toBool()) emit passwordToRemember(connectionId(), QString(), password);
    SpiceLoop::runAndWait([this] { close(); });
    m_stopping = false;
    setStatus(Status::Connecting, tr("Signing in…"));
    SpiceLoop::run([this] { open(); });
}

void SpiceClientSession::fail(const QString &message, const QString &outcome)
{
    QMetaObject::invokeMethod(this, [this, message, outcome] {
        if (m_stopping) return;
        m_stopping = true;
        m_audio->stopRecording();
        m_audio->stopPlayback();
        SpiceLoop::run([this] { close(); });
        setStatus(m_wasConnected && outcome == QLatin1String("completed") ? Status::Closed : Status::Failed,
                  message, outcome);
    }, Qt::QueuedConnection);
}

// ---------------------------------------------------------------- SPICE loop

void SpiceClientSession::open()
{
    if (m_spice || m_stopping) return;
    m_opened = false;
    m_authFailed = false;
    m_tlsFailed = false;
    m_spice = spice_session_new();

    const QVariantMap spice = m_connection.value("spice").toMap();
    const QByteArray hostBytes = spiceHost();
    // Through a jump host the tunnel forwards the port first, then the TLS port.
    const int port = connectPort(0, m_connection.value("port").toInt() > 0 ? m_connection.value("port").toInt() : 5900);
    const int tlsPort = tlsConnectPort();
    const QByteArray portText = QByteArray::number(port);
    g_object_set(m_spice, "host", hostBytes.constData(), nullptr);
    // A .vv file can name only a TLS port.
    if (!spice.value("tlsOnly").toBool()) g_object_set(m_spice, "port", portText.constData(), nullptr);
    if (tlsPort > 0) {
        const QByteArray tlsText = QByteArray::number(tlsPort);
        g_object_set(m_spice, "tls-port", tlsText.constData(), nullptr);
    }
    if (!m_password.isEmpty()) {
        const QByteArray pw = m_password.toUtf8();
        g_object_set(m_spice, "password", pw.constData(), nullptr);
    }
    const QByteArray proxy = spice.value("proxy").toString().toUtf8();
    if (!proxy.isEmpty()) g_object_set(m_spice, "proxy", proxy.constData(), nullptr);
    const QByteArray ca = spice.value("ca").toString().toUtf8();
    if (!ca.isEmpty()) {
        GByteArray *bytes = g_byte_array_new();
        g_byte_array_append(bytes, reinterpret_cast<const guint8 *>(ca.constData()), guint(ca.size()));
        g_object_set(m_spice, "ca", bytes, nullptr);
        g_byte_array_unref(bytes);
    }
    const QByteArray subject = spice.value("hostSubject").toString().toUtf8();
    if (!m_pinnedKey.isEmpty()) {
        // A certificate the user trusted: its public key is the check.
        GByteArray *bytes = g_byte_array_new();
        g_byte_array_append(bytes, reinterpret_cast<const guint8 *>(m_pinnedKey.constData()), guint(m_pinnedKey.size()));
        g_object_set(m_spice, "pubkey", bytes, "verify", SPICE_SESSION_VERIFY_PUBKEY, nullptr);
        g_byte_array_unref(bytes);
    } else if (!subject.isEmpty()) {
        g_object_set(m_spice, "cert-subject", subject.constData(), "verify", SPICE_SESSION_VERIFY_SUBJECT, nullptr);
    }
    // Sound when it's wanted; the picture is ours to draw. No USB devices.
    const bool audio = option("audio", true) || option("microphone", false);
    g_object_set(m_spice, "enable-audio", audio ? TRUE : FALSE, "enable-usbredir", FALSE, nullptr);
    // A folder the guest can open (through spice-webdavd).
    const QString shared = spice.value("sharedFolder").toString();
    if (!shared.isEmpty() && QFileInfo(shared).isDir()) {
        const QByteArray dir = QFile::encodeName(QDir::cleanPath(shared));
        g_object_set(m_spice, "shared-dir", dir.constData(), "share-dir-ro", option("sharedReadOnly", false) ? TRUE : FALSE, nullptr);
    } else {
        g_object_set(m_spice, "shared-dir", static_cast<const char *>(nullptr), nullptr);
    }

    g_signal_connect(m_spice, "channel-new", G_CALLBACK(channelNew), this);
    g_signal_connect(m_spice, "notify::name", G_CALLBACK(nameNotify), this);
    if (!spice_session_connect(m_spice))
        fail(tr("Couldn't start a SPICE connection to %1.").arg(host()), QStringLiteral("failed"));
}

void SpiceClientSession::close()
{
    if (!m_spice) return;
    for (SpiceChannel **c : {&m_mainChannel, &m_inputsChannel, &m_cursorChannel, &m_playbackChannel,
                             &m_recordChannel, &m_webdavChannel}) {
        if (*c) {
            g_signal_handlers_disconnect_by_data(*c, this);
            g_object_unref(*c);
            *c = nullptr;
        }
    }
    for (Display &d : m_displays) {
        g_signal_handlers_disconnect_by_data(d.channel, this);
        g_object_unref(d.channel);
    }
    m_displays.clear();
    if (m_copyCancel) {
        g_cancellable_cancel(m_copyCancel);
        g_object_unref(m_copyCancel);
        m_copyCancel = nullptr;
    }
    m_agent = false;
    g_signal_handlers_disconnect_by_data(m_spice, this);
    spice_session_disconnect(m_spice);
    g_object_unref(m_spice);
    m_spice = nullptr;
    m_buttons = 0;
    m_lastX = m_lastY = -1;
}

void SpiceClientSession::onChannelNew(SpiceChannel *channel)
{
    int id = 0;
    g_object_get(channel, "channel-id", &id, nullptr);
    if (SPICE_IS_MAIN_CHANNEL(channel)) {
        m_mainChannel = SPICE_CHANNEL(g_object_ref(channel));
        g_signal_connect(channel, "channel-event", G_CALLBACK(channelEvent), this);
        g_signal_connect(channel, "notify::agent-connected", G_CALLBACK(agentNotify), this);
        g_signal_connect(channel, "notify::mouse-mode", G_CALLBACK(mouseModeNotify), this);
        g_signal_connect(channel, "main-clipboard-selection-grab", G_CALLBACK(clipboardGrab), this);
        g_signal_connect(channel, "main-clipboard-selection", G_CALLBACK(clipboardData), this);
        g_signal_connect(channel, "main-clipboard-selection-request", G_CALLBACK(clipboardRequest), this);
        return; // the session connects the main channel itself
    }
    if (SPICE_IS_DISPLAY_CHANNEL(channel)) {
        if (m_displays.contains(id)) return;
        Display d;
        d.channel = SPICE_CHANNEL(g_object_ref(channel));
        m_displays.insert(id, d);
        // The first display's problems are the session's.
        if (id == 0) g_signal_connect(channel, "channel-event", G_CALLBACK(channelEvent), this);
        g_signal_connect(channel, "display-primary-create", G_CALLBACK(primaryCreate), this);
        g_signal_connect(channel, "display-primary-destroy", G_CALLBACK(primaryDestroy), this);
        g_signal_connect(channel, "display-invalidate", G_CALLBACK(invalidate), this);
        g_signal_connect(channel, "notify::monitors", G_CALLBACK(monitorsNotify), this);
        spice_channel_connect(channel);
        return;
    }
    if (SPICE_IS_INPUTS_CHANNEL(channel)) {
        if (m_inputsChannel) return;
        m_inputsChannel = SPICE_CHANNEL(g_object_ref(channel));
        spice_channel_connect(channel);
        return;
    }
    if (SPICE_IS_CURSOR_CHANNEL(channel)) {
        if (id != 0 || m_cursorChannel) return;
        m_cursorChannel = SPICE_CHANNEL(g_object_ref(channel));
        g_signal_connect(channel, "notify::cursor", G_CALLBACK(cursorNotify), this);
        g_signal_connect(channel, "cursor-hide", G_CALLBACK(cursorHide), this);
        spice_channel_connect(channel);
        return;
    }
    if (SPICE_IS_PLAYBACK_CHANNEL(channel)) {
        if (m_playbackChannel || !option("audio", true)) return;
        m_playbackChannel = SPICE_CHANNEL(g_object_ref(channel));
        g_signal_connect(channel, "playback-start", G_CALLBACK(playbackStart), this);
        g_signal_connect(channel, "playback-data", G_CALLBACK(playbackData), this);
        g_signal_connect(channel, "playback-stop", G_CALLBACK(playbackStop), this);
        g_signal_connect(channel, "playback-get-delay", G_CALLBACK(playbackDelay), this);
        g_signal_connect(channel, "notify::mute", G_CALLBACK(playbackMute), this);
        spice_channel_connect(channel);
        return;
    }
    if (SPICE_IS_RECORD_CHANNEL(channel)) {
        if (m_recordChannel || !option("microphone", false) || m_viewOnly) return;
        m_recordChannel = SPICE_CHANNEL(g_object_ref(channel));
        g_signal_connect(channel, "record-start", G_CALLBACK(recordStart), this);
        g_signal_connect(channel, "record-stop", G_CALLBACK(recordStop), this);
        spice_channel_connect(channel);
        return;
    }
    if (SPICE_IS_WEBDAV_CHANNEL(channel)) {
        gchar *dir = nullptr;
        g_object_get(m_spice, "shared-dir", &dir, nullptr);
        const bool sharing = dir && *dir;
        g_free(dir);
        if (m_webdavChannel || !sharing) return;
        m_webdavChannel = SPICE_CHANNEL(g_object_ref(channel));
        spice_channel_connect(channel);
        return;
    }
    // USB, smartcard and port channels stay closed.
}

void SpiceClientSession::onChannelEvent(SpiceChannel *channel, int event)
{
    const bool isMain = channel == m_mainChannel;
    if (event == SPICE_CHANNEL_OPENED) {
        if (isMain && !m_opened) {
            m_opened = true;
            onMouseModeChanged();
            QMetaObject::invokeMethod(this, [this] {
                if (m_stopping) return;
                m_wasConnected = true;
                setStatus(Status::Connected);
            }, Qt::QueuedConnection);
        }
        return;
    }
    if (!isMain && event == SPICE_CHANNEL_CLOSED) return;

    const GError *err = spice_channel_get_error(channel);
    const QString detail = err ? QString::fromUtf8(err->message) : QString();
    const QString suffix = detail.isEmpty() ? QString() : QStringLiteral("\n") + detail;
    switch (event) {
    case SPICE_CHANNEL_ERROR_AUTH:
        if (m_authFailed) return;
        m_authFailed = true;
        QMetaObject::invokeMethod(this, [this] {
            if (m_stopping) return;
            m_stopping = true;
            SpiceLoop::run([this] { close(); });
            const bool hadPassword = !m_password.isEmpty();
            m_askKind = QStringLiteral("password");
            m_prompt = QStringLiteral("credentials");
            setStatus(Status::Authenticating, hadPassword ? tr("The password for %1 was not accepted. Try again.").arg(host())
                                                          : tr("Sign in to %1").arg(host()));
            emit credentialsRequested();
        }, Qt::QueuedConnection);
        return;
    case SPICE_CHANNEL_ERROR_CONNECT:
        if (m_opened) fail(tr("The connection to %1 was lost.").arg(host()) + suffix, QStringLiteral("lost"));
        else fail(tr("Couldn't reach %1. Check the address and port, and that the virtual machine is running "
                     "with a SPICE display.").arg(host()),
                  QStringLiteral("unreachable"));
        return;
    case SPICE_CHANNEL_ERROR_TLS:
        if (m_tlsFailed) return;
        m_tlsFailed = true;
        QMetaObject::invokeMethod(this, [this, suffix] {
            if (m_stopping) return;
            // Proxmox's .vv file brings its own authority; a self-signed
            // certificate (libvirt, oVirt, QEMU by hand) is the user's call.
            if (!m_certAsked && tlsConnectPort() > 0 && m_connection.value("spice").toMap().value("proxy").toString().isEmpty()) {
                askAboutCertificate();
                return;
            }
            fail(tr("The secure connection to %1 failed: its certificate couldn't be checked.").arg(host()) + suffix,
                 QStringLiteral("failed"));
        }, Qt::QueuedConnection);
        return;
    case SPICE_CHANNEL_ERROR_LINK:
        fail(tr("%1 refused the SPICE connection.").arg(host()) + suffix, QStringLiteral("failed"));
        return;
    case SPICE_CHANNEL_ERROR_IO:
        fail(tr("The connection to %1 was lost.").arg(host()) + suffix, QStringLiteral("lost"));
        return;
    case SPICE_CHANNEL_CLOSED:
        if (m_authFailed) return;
        fail(m_opened ? tr("%1 closed the console.").arg(host()) : tr("%1 closed the connection.").arg(host()),
             m_opened ? QStringLiteral("completed") : QStringLiteral("failed"));
        return;
    default:
        return;
    }
}

void SpiceClientSession::onPrimaryCreate(SpiceChannel *channel, int format, int width, int height, int stride, void *data)
{
    int id = 0;
    g_object_get(channel, "channel-id", &id, nullptr);
    if (!m_displays.contains(id)) return;
    if (format != SPICE_SURFACE_FMT_32_xRGB && format != SPICE_SURFACE_FMT_32_ARGB) {
        fail(tr("%1 sent its screen in a format Phosphor can't show (%2).").arg(host()).arg(format),
             QStringLiteral("failed"));
        return;
    }
    Display &d = m_displays[id];
    d.primary = static_cast<const unsigned char *>(data);
    d.stride = stride;
    d.size = QSize(width, height);
    rebuildViews();
}

void SpiceClientSession::onPrimaryDestroy(SpiceChannel *channel)
{
    int id = 0;
    g_object_get(channel, "channel-id", &id, nullptr);
    // Keep showing the last picture until the next one.
    if (m_displays.contains(id)) m_displays[id].primary = nullptr;
}

void SpiceClientSession::onMonitors(SpiceChannel *channel)
{
    int id = 0;
    g_object_get(channel, "channel-id", &id, nullptr);
    if (!m_displays.contains(id)) return;
    GArray *monitors = nullptr;
    g_object_get(channel, "monitors", &monitors, nullptr);
    QVector<QRect> rects;
    if (monitors) {
        for (guint i = 0; i < monitors->len; ++i) {
            const auto &m = g_array_index(monitors, SpiceDisplayMonitorConfig, i);
            rects << QRect(int(m.x), int(m.y), int(m.width), int(m.height));
        }
        g_array_unref(monitors);
    }
    m_displays[id].monitors = rects;
    rebuildViews();
}

// The guest's monitors, in order; keeps showing the same one where it can,
// and starts the picture over when what's shown changed.
void SpiceClientSession::rebuildViews()
{
    QVector<View> views;
    for (auto it = m_displays.cbegin(); it != m_displays.cend(); ++it) {
        const Display &d = it.value();
        if (!d.primary) continue;
        const QRect surface(QPoint(), d.size);
        QVector<QRect> parts;
        for (const QRect &r : d.monitors) {
            const QRect c = r.intersected(surface);
            if (!c.isEmpty()) parts << c;
        }
        if (parts.size() <= 1) views << View{it.key(), parts.value(0, surface)};
        else for (const QRect &c : parts) views << View{it.key(), c};
    }
    if (views.isEmpty()) return;
    const View before = m_views.value(m_view);
    int index = views.indexOf(before);
    if (index < 0) index = qBound(0, m_view, int(views.size()) - 1); // resized: the same place in the list
    m_views = views;
    m_view = index;

    const View &v = m_views[m_view];
    const Display &d = m_displays[v.channelId];
    {
        QMutexLocker lock(&m_frameMutex);
        m_frame = QImage(v.rect.size(), QImage::Format_RGB32);
        for (int y = 0; y < v.rect.height(); ++y)
            std::memcpy(m_frame.scanLine(y), d.primary + qsizetype(v.rect.top() + y) * d.stride + v.rect.left() * 4,
                        size_t(v.rect.width()) * 4);
    }
    const QSize size = v.rect.size();
    const int count = int(m_views.size()), current = m_view;
    QMetaObject::invokeMethod(this, [this, size, count, current] {
        m_frameSize = size;
        const bool displays = m_displayCount != count || m_currentDisplay != current;
        m_displayCount = count;
        m_currentDisplay = current;
        if (displays) emit displaysChanged();
        emit frameSizeChanged();
        emit frameUpdated(QRect(QPoint(), size));
    }, Qt::QueuedConnection);
}

void SpiceClientSession::onInvalidate(SpiceChannel *channel, int x, int y, int w, int h)
{
    if (m_views.isEmpty()) return;
    int id = 0;
    g_object_get(channel, "channel-id", &id, nullptr);
    const View &v = m_views.value(m_view);
    if (id != v.channelId) return;
    const Display &d = m_displays.value(id);
    if (!d.primary) return;
    const QRect r = QRect(x, y, w, h).intersected(v.rect).intersected(QRect(QPoint(), d.size));
    if (r.isEmpty()) return;
    const QRect out = r.translated(-v.rect.topLeft());
    {
        QMutexLocker lock(&m_frameMutex);
        if (m_frame.size() != v.rect.size()) return;
        for (int row = r.top(); row <= r.bottom(); ++row)
            std::memcpy(m_frame.scanLine(row - v.rect.top()) + out.left() * 4,
                        d.primary + qsizetype(row) * d.stride + r.left() * 4, size_t(r.width()) * 4);
    }
    emit frameUpdated(out);
}

void SpiceClientSession::setCurrentDisplay(int index)
{
    SpiceLoop::run([this, index] {
        if (index < 0 || index >= m_views.size() || index == m_view) return;
        m_view = index;
        m_lastX = m_lastY = -1;
        rebuildViews(); // same list: keeps m_view and draws that monitor
    });
}

void SpiceClientSession::onCursor(SpiceChannel *channel)
{
    SpiceCursorShape *shape = nullptr;
    g_object_get(channel, "cursor", &shape, nullptr);
    if (!shape) return;
    QImage img;
    if (shape->data && shape->width > 0 && shape->height > 0)
        img = QImage(static_cast<const uchar *>(shape->data), shape->width, shape->height, shape->width * 4,
                     QImage::Format_RGBA8888).copy();
    const int hx = shape->hot_spot_x, hy = shape->hot_spot_y;
    g_boxed_free(SPICE_TYPE_CURSOR_SHAPE, shape);
    emit cursorChanged(img, hx, hy);
}

void SpiceClientSession::onCursorHide()
{
    QImage blank(1, 1, QImage::Format_ARGB32);
    blank.fill(Qt::transparent);
    emit cursorChanged(blank, 0, 0);
}

void SpiceClientSession::onAgentChanged()
{
    gboolean agent = FALSE;
    if (m_mainChannel) g_object_get(m_mainChannel, "agent-connected", &agent, nullptr);
    m_agent = agent;
    applyMonitorSize();
}

void SpiceClientSession::onMouseModeChanged()
{
    if (!m_mainChannel) return;
    int mode = SPICE_MOUSE_MODE_CLIENT;
    g_object_get(m_mainChannel, "mouse-mode", &mode, nullptr);
    m_clientMouse = mode == SPICE_MOUSE_MODE_CLIENT;
}

void SpiceClientSession::onNameChanged()
{
    gchar *name = nullptr;
    g_object_get(m_spice, "name", &name, nullptr);
    const QString n = QString::fromUtf8(name ? name : "");
    g_free(name);
    QMetaObject::invokeMethod(this, [this, n] {
        m_serverName = n;
        emit frameSizeChanged(); // serverName's notify signal
    }, Qt::QueuedConnection);
}

void SpiceClientSession::applyMonitorSize()
{
    if (!m_mainChannel || m_wantedSize.isEmpty()) return;
    gboolean agent = FALSE;
    g_object_get(m_mainChannel, "agent-connected", &agent, nullptr);
    if (!agent) return;
    // Every monitor the size of the window, side by side; the window shows
    // one at a time. The last call sends them all together.
    auto *main = SPICE_MAIN_CHANNEL(m_mainChannel);
    const int n = wantedMonitors();
    for (int i = 0; i < n; ++i) {
        spice_main_channel_update_display_enabled(main, i, TRUE, FALSE);
        spice_main_channel_update_display(main, i, i * m_wantedSize.width(), 0,
                                          m_wantedSize.width(), m_wantedSize.height(), i == n - 1);
    }
}

// ---- sound (SPICE loop; the audio itself plays on the UI thread) ----

void SpiceClientSession::onPlaybackStart(int format, int channels, int rate)
{
    if (format != SPICE_AUDIO_FMT_S16) return;
    QMetaObject::invokeMethod(m_audio, [audio = m_audio, channels, rate] { audio->startPlayback(channels, rate); },
                              Qt::QueuedConnection);
    onPlaybackMute();
}

void SpiceClientSession::onPlaybackData(const void *data, int size)
{
    if (size <= 0) return;
    const QByteArray pcm(static_cast<const char *>(data), size);
    QMetaObject::invokeMethod(m_audio, [audio = m_audio, pcm] { audio->play(pcm); }, Qt::QueuedConnection);
}

void SpiceClientSession::onPlaybackStop()
{
    QMetaObject::invokeMethod(m_audio, [audio = m_audio] { audio->stopPlayback(); }, Qt::QueuedConnection);
}

void SpiceClientSession::onPlaybackDelay()
{
    if (m_playbackChannel)
        spice_playback_channel_set_delay(SPICE_PLAYBACK_CHANNEL(m_playbackChannel), guint32(m_audio->delayMs()));
}

void SpiceClientSession::onPlaybackMute()
{
    if (!m_playbackChannel) return;
    gboolean mute = FALSE;
    g_object_get(m_playbackChannel, "mute", &mute, nullptr);
    QMetaObject::invokeMethod(m_audio, [audio = m_audio, mute] { audio->setMuted(mute); }, Qt::QueuedConnection);
}

void SpiceClientSession::onRecordStart(int format, int channels, int rate)
{
    if (format != SPICE_AUDIO_FMT_S16) return;
    QMetaObject::invokeMethod(m_audio, [this, channels, rate] {
        if (m_stopping) return;
        m_audio->startRecording(channels, rate, [this](const QByteArray &pcm) {
            SpiceLoop::run([this, pcm] {
                if (m_recordChannel)
                    spice_record_channel_send_data(SPICE_RECORD_CHANNEL(m_recordChannel),
                                                   const_cast<char *>(pcm.constData()), gsize(pcm.size()), 0);
            });
        });
    }, Qt::QueuedConnection);
}

void SpiceClientSession::onRecordStop()
{
    QMetaObject::invokeMethod(m_audio, [audio = m_audio] { audio->stopRecording(); }, Qt::QueuedConnection);
}

bool SpiceClientSession::onClipboardGrab(unsigned selection, const unsigned *types, unsigned count)
{
    if (selection != VD_AGENT_CLIPBOARD_SELECTION_CLIPBOARD || !option("clipboard", true)) return TRUE;
    for (unsigned i = 0; i < count; ++i) {
        if (types[i] == VD_AGENT_CLIPBOARD_UTF8_TEXT) {
            spice_main_channel_clipboard_selection_request(SPICE_MAIN_CHANNEL(m_mainChannel), selection,
                                                           VD_AGENT_CLIPBOARD_UTF8_TEXT);
            break;
        }
    }
    return TRUE;
}

void SpiceClientSession::onClipboardData(unsigned selection, unsigned type, const void *data, unsigned size)
{
    if (selection != VD_AGENT_CLIPBOARD_SELECTION_CLIPBOARD || type != VD_AGENT_CLIPBOARD_UTF8_TEXT) return;
    QString text = QString::fromUtf8(static_cast<const char *>(data), int(size));
    while (text.endsWith(QChar(0))) text.chop(1);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    m_outgoingClipboard = text.toUtf8(); // so we don't hand it straight back
    emit remoteClipboard(text);
}

bool SpiceClientSession::onClipboardRequest(unsigned selection, unsigned type)
{
    if (selection != VD_AGENT_CLIPBOARD_SELECTION_CLIPBOARD || type != VD_AGENT_CLIPBOARD_UTF8_TEXT) return FALSE;
    spice_main_channel_clipboard_selection_notify(SPICE_MAIN_CHANNEL(m_mainChannel), selection, type,
                                                  reinterpret_cast<const guchar *>(m_outgoingClipboard.constData()),
                                                  gsize(m_outgoingClipboard.size()));
    return TRUE;
}

// ---------------------------------------------------------------- input (UI thread)

void SpiceClientSession::pointerEvent(int x, int y, int buttonMask)
{
    if (m_viewOnly || m_status != Status::Connected) return;
    SpiceLoop::run([this, x, y, buttonMask] {
        if (!m_inputsChannel) return;
        auto *inputs = SPICE_INPUTS_CHANNEL(m_inputsChannel);
        const int held = buttonMask & 7; // SPICE's button-state bits are ours
        if (x != m_lastX || y != m_lastY) {
            if (m_clientMouse) {
                // Which monitor: its channel, or (several on one channel)
                // its number; the position is on the channel's surface.
                const View v = m_views.value(m_view);
                int monitor = 0;
                for (int i = 0; i < m_view; ++i) if (m_views[i].channelId == v.channelId) ++monitor;
                const int display = v.channelId == 0 && monitor > 0 ? monitor : v.channelId;
                spice_inputs_channel_position(inputs, x + v.rect.x(), y + v.rect.y(), display, held);
            }
            else if (m_lastX >= 0)
                spice_inputs_channel_motion(inputs, x - m_lastX, y - m_lastY, held);
            m_lastX = x;
            m_lastY = y;
        }
        for (const auto &b : kButtons) {
            const bool now = buttonMask & b.bit, was = m_buttons & b.bit;
            if (now && !was) spice_inputs_channel_button_press(inputs, b.button, held);
            else if (!now && was) spice_inputs_channel_button_release(inputs, b.button, held);
        }
        m_buttons = buttonMask;
    });
}

void SpiceClientSession::keyEventEx(quint32 keysym, quint32 nativeScanCode, quint32 nativeVirtualKey,
                                    const QString &text, bool down)
{
    Q_UNUSED(keysym) Q_UNUSED(text)
    if (m_viewOnly || m_status != Status::Connected) return;
    const quint32 scancode = KeyMap::pcScancode(nativeScanCode, nativeVirtualKey);
    if (scancode == 0) return;
    SpiceLoop::run([this, scancode, down] {
        if (!m_inputsChannel) return;
        if (down) spice_inputs_channel_key_press(SPICE_INPUTS_CHANNEL(m_inputsChannel), scancode);
        else spice_inputs_channel_key_release(SPICE_INPUTS_CHANNEL(m_inputsChannel), scancode);
    });
}

void SpiceClientSession::sendCtrlAltDel()
{
    if (m_viewOnly || m_status != Status::Connected) return;
    SpiceLoop::run([this] {
        if (!m_inputsChannel) return;
        auto *inputs = SPICE_INPUTS_CHANNEL(m_inputsChannel);
        for (const guint sc : {0x1Du, 0x38u, 0x153u}) spice_inputs_channel_key_press(inputs, sc);
        for (const guint sc : {0x153u, 0x38u, 0x1Du}) spice_inputs_channel_key_release(inputs, sc);
    });
}

void SpiceClientSession::setViewportSize(const QSize &devicePixels, qreal devicePixelRatio)
{
    if (!option("resize", true) || m_viewOnly) return;
    // The window's size in points: a Retina window at 2x would otherwise make
    // the guest's text half as large.
    const qreal dpr = devicePixelRatio > 0 ? devicePixelRatio : 1.0;
    QSize want(qRound(devicePixels.width() / dpr) & ~1, qRound(devicePixels.height() / dpr) & ~1);
    if (want.width() < 640 || want.height() < 400) return;
    SpiceLoop::run([this, want] {
        m_wantedSize = want;
        applyMonitorSize();
    });
}

void SpiceClientSession::sendClipboardText(const QString &text)
{
    if (m_viewOnly || !option("clipboard", true)) return;
    const QByteArray utf8 = text.toUtf8();
    SpiceLoop::run([this, utf8] {
        if (!m_mainChannel || utf8 == m_outgoingClipboard) return;
        gboolean agent = FALSE;
        g_object_get(m_mainChannel, "agent-connected", &agent, nullptr);
        if (!agent) return;
        m_outgoingClipboard = utf8;
        guint32 type = VD_AGENT_CLIPBOARD_UTF8_TEXT;
        spice_main_channel_clipboard_selection_grab(SPICE_MAIN_CHANNEL(m_mainChannel),
                                                    VD_AGENT_CLIPBOARD_SELECTION_CLIPBOARD, &type, 1);
    });
}

// ---- certificate (UI thread) ----

void SpiceClientSession::askAboutCertificate()
{
    m_certAsked = true;
    m_stopping = true;
    SpiceLoop::run([this] { close(); });
    setStatus(Status::Connecting, tr("Checking the certificate of %1…").arg(host()));

    auto stop = std::make_shared<std::atomic_bool>(false);
    m_fetchStop = stop;
    QPointer<SpiceClientSession> self(this);
    const QByteArray address = spiceHost();
    const int port = tlsConnectPort();
    std::thread([self, stop, address, port] {
        AbortableSocket net;
        QString error;
        VncCertificate::Info cert;
        bool ok = false;
        const qintptr sock = net.connect(address, port, *stop, &error);
        if (sock != -1) {
            ok = VncCertificate::fetchTls(sock, *stop, &cert, &error);
            net.close(sock);
        }
        if (*stop) return;
        const QVariantMap info{
            {"commonName", cert.commonName}, {"issuer", cert.issuer}, {"fingerprint", cert.fingerprint},
            {"keyType", cert.keyType}, {"publicKey", QString::fromLatin1(cert.publicKey.toBase64())}, {"name", cert.name},
        };
        QMetaObject::invokeMethod(qApp, [self, ok, info, error] {
            if (self) self->certificateFetched(ok, info, error);
        }, Qt::QueuedConnection);
    }).detach();
}

void SpiceClientSession::certificateFetched(bool ok, const QVariantMap &info, const QString &error)
{
    if (m_status != Status::Connecting) return; // stopped meanwhile
    if (!ok || info.value("publicKey").toString().isEmpty()) {
        setStatus(Status::Failed, tr("The secure connection to %1 failed: its certificate couldn't be checked.").arg(host())
                                      + (error.isEmpty() ? QString() : QStringLiteral("\n") + error),
                  QStringLiteral("failed"));
        return;
    }
    const QJsonObject known = loadKnownCertificates().value(certificateId()).toObject();
    const bool changed = !known.isEmpty() && known.value("sha256").toString() != info.value("fingerprint").toString();
    m_pendingCert = info;
    m_certificate = info;
    m_certificate.insert("kind", QStringLiteral("spicecert"));
    m_certificate.insert("host", host());
    m_certificate.insert("port", m_connection.value("spice").toMap().value("tlsPort").toInt());
    m_certificate.insert("oldFingerprint", known.value("fingerprint").toString());
    m_certificate.insert("changed", changed);
    m_certificate.remove("publicKey");
    m_prompt = QStringLiteral("certificate");
    setStatus(Status::Authenticating, tr("Check the identity of %1").arg(host()));
    emit certificateRequested();
}

void SpiceClientSession::answerCertificate(int decision)
{
    if (m_pendingCert.isEmpty()) return;
    const QVariantMap cert = m_pendingCert;
    m_pendingCert.clear();
    m_prompt = QStringLiteral("credentials");
    if (decision == 0) { stop(); return; }
    m_pinnedKey = QByteArray::fromBase64(cert.value("publicKey").toString().toLatin1());
    if (decision == 1) {
        saveKnownCertificate(certificateId(), QJsonObject{
            {"sha256", cert.value("fingerprint").toString()},
            {"fingerprint", cert.value("fingerprint").toString()},
            {"publicKey", cert.value("publicKey").toString()},
            {"name", cert.value("name").toString()},
        });
    }
    m_stopping = false;
    setStatus(Status::Connecting, tr("Connecting to %1…").arg(host()));
    SpiceLoop::run([this] { open(); });
}

// ---- files ----

namespace {
// One drop's copy. The callbacks run on the SPICE loop; once the session has
// closed (cancel set), they only free this.
struct FileCopy
{
    QPointer<SpiceClientSession> session;
    GCancellable *cancel = nullptr;
    QString what; // "3 files", "report.pdf"
};
} // namespace

void SpiceClientSession::dropFiles(const QStringList &paths)
{
    QStringList files;
    int folders = 0;
    for (const QString &p : paths) {
        if (QFileInfo(p).isFile()) files << p;
        else ++folders;
    }
    if (files.isEmpty()) {
        emit fileNotice(folders ? tr("Folders can't be copied to the virtual machine; drag the files inside them.")
                                : tr("Nothing to copy."), 1, true);
        return;
    }
    const QString what = files.size() == 1 ? QFileInfo(files.first()).fileName() : tr("%n files", nullptr, int(files.size()));
    emit fileNotice(tr("Copying %1 to the virtual machine…").arg(what), 0, false);
    QPointer<SpiceClientSession> self(this);
    SpiceLoop::run([this, self, files, what] {
        if (!m_mainChannel || !m_agent) {
            QMetaObject::invokeMethod(this, [this] {
                emit fileNotice(tr("The virtual machine needs the SPICE agent to receive files."), 1, true);
            }, Qt::QueuedConnection);
            return;
        }
        if (!m_copyCancel) m_copyCancel = g_cancellable_new();
        auto *copy = new FileCopy{self, G_CANCELLABLE(g_object_ref(m_copyCancel)), what};
        QVector<GFile *> sources;
        for (const QString &f : files) sources << g_file_new_for_path(f.toUtf8().constData());
        sources << nullptr;
        spice_main_channel_file_copy_async(
            SPICE_MAIN_CHANNEL(m_mainChannel), sources.data(), G_FILE_COPY_NONE, copy->cancel,
            [](goffset done, goffset total, gpointer data) {
                auto *c = static_cast<FileCopy *>(data);
                if (g_cancellable_is_cancelled(c->cancel) || total <= 0) return;
                const qreal progress = qreal(done) / qreal(total);
                QMetaObject::invokeMethod(c->session, [s = c->session, what = c->what, progress] {
                    if (s) emit s->fileNotice(SpiceClientSession::tr("Copying %1 to the virtual machine…").arg(what), progress, false);
                }, Qt::QueuedConnection);
            },
            copy,
            [](GObject *source, GAsyncResult *result, gpointer data) {
                auto *c = static_cast<FileCopy *>(data);
                GError *error = nullptr;
                const bool ok = spice_main_channel_file_copy_finish(SPICE_MAIN_CHANNEL(source), result, &error);
                const QString detail = error ? QString::fromUtf8(error->message) : QString();
                const bool cancelled = g_cancellable_is_cancelled(c->cancel);
                if (error) g_error_free(error);
                if (!cancelled) {
                    QMetaObject::invokeMethod(c->session, [s = c->session, what = c->what, ok, detail] {
                        if (!s) return;
                        emit s->fileNotice(ok ? SpiceClientSession::tr("Copied %1 to the virtual machine (its Downloads folder, or the desktop on Windows).").arg(what)
                                              : SpiceClientSession::tr("Couldn't copy %1: %2").arg(what, detail), 1, true);
                    }, Qt::QueuedConnection);
                }
                g_object_unref(c->cancel);
                delete c;
            },
            copy);
        for (GFile *f : sources) if (f) g_object_unref(f);
    });
}
