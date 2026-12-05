#include "SpiceSession.h"

#include "KeyMap.h"
#include "SpiceLoop.h"

#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QVector>

// GLib uses "signals" as a name, which Qt defines as a macro.
#pragma push_macro("signals")
#undef signals
#include <spice-client.h>
#include <spice/vd_agent.h>
#pragma pop_macro("signals")

#include <cstring>

namespace {

SpiceClientSession *self(gpointer data) { return static_cast<SpiceClientSession *>(data); }

void channelNew(SpiceSession *, SpiceChannel *channel, gpointer data) { self(data)->onChannelNew(channel); }
void channelEvent(SpiceChannel *channel, SpiceChannelEvent event, gpointer data) { self(data)->onChannelEvent(channel, event); }
void primaryCreate(SpiceChannel *, gint format, gint width, gint height, gint stride, gint, gpointer imgdata, gpointer data)
{
    self(data)->onPrimaryCreate(format, width, height, stride, imgdata);
}
void primaryDestroy(SpiceChannel *, gpointer data) { self(data)->onPrimaryDestroy(); }
void invalidate(SpiceChannel *, gint x, gint y, gint w, gint h, gpointer data) { self(data)->onInvalidate(x, y, w, h); }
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

} // namespace

SpiceClientSession::SpiceClientSession(const QVariantMap &connection, const QString &password, QObject *parent)
    : Session(connection, parent)
    , m_password(password)
{
    m_viewOnly = option("viewOnly", false);
    loadZoom(0);
}

SpiceClientSession::~SpiceClientSession()
{
    m_stopping = true;
    SpiceLoop::runAndWait([this] { close(); });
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
    setStatus(Status::Connecting, tr("Connecting to %1…").arg(host()));
    SpiceLoop::run([this] { open(); });
}

void SpiceClientSession::stop()
{
    m_stopping = true;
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
    m_spice = spice_session_new();

    const QVariantMap spice = m_connection.value("spice").toMap();
    const QString address = spice.value("address").toString();
    const QByteArray hostBytes = throughTunnel() ? connectHost() : (address.isEmpty() ? host() : address).toUtf8();
    // Through a jump host the tunnel forwards the port first, then the TLS port.
    const int port = connectPort(0, m_connection.value("port").toInt() > 0 ? m_connection.value("port").toInt() : 5900);
    const int tlsPort = spice.value("tlsPort").toInt() > 0 ? connectPort(1, spice.value("tlsPort").toInt()) : 0;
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
    if (!subject.isEmpty())
        g_object_set(m_spice, "cert-subject", subject.constData(), "verify", SPICE_SESSION_VERIFY_SUBJECT, nullptr);
    // No sound, USB or shared folders yet; and the picture is ours to draw.
    g_object_set(m_spice, "enable-audio", FALSE, "enable-usbredir", FALSE, nullptr);

    g_signal_connect(m_spice, "channel-new", G_CALLBACK(channelNew), this);
    g_signal_connect(m_spice, "notify::name", G_CALLBACK(nameNotify), this);
    if (!spice_session_connect(m_spice))
        fail(tr("Couldn't start a SPICE connection to %1.").arg(host()), QStringLiteral("failed"));
}

void SpiceClientSession::close()
{
    if (!m_spice) return;
    for (SpiceChannel **c : {&m_mainChannel, &m_displayChannel, &m_inputsChannel, &m_cursorChannel}) {
        if (*c) {
            g_signal_handlers_disconnect_by_data(*c, this);
            g_object_unref(*c);
            *c = nullptr;
        }
    }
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
    m_primary = nullptr;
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
        if (id != 0 || m_displayChannel) return; // one monitor for now
        m_displayChannel = SPICE_CHANNEL(g_object_ref(channel));
        g_signal_connect(channel, "channel-event", G_CALLBACK(channelEvent), this);
        g_signal_connect(channel, "display-primary-create", G_CALLBACK(primaryCreate), this);
        g_signal_connect(channel, "display-primary-destroy", G_CALLBACK(primaryDestroy), this);
        g_signal_connect(channel, "display-invalidate", G_CALLBACK(invalidate), this);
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
    // Sound, USB, smartcard, WebDAV and port channels stay closed.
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
        fail(tr("The secure connection to %1 failed: its certificate couldn't be checked.").arg(host()) + suffix,
             QStringLiteral("failed"));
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

void SpiceClientSession::onPrimaryCreate(int format, int width, int height, int stride, void *data)
{
    if (format != SPICE_SURFACE_FMT_32_xRGB && format != SPICE_SURFACE_FMT_32_ARGB) {
        fail(tr("%1 sent its screen in a format Phosphor can't show (%2).").arg(host()).arg(format),
             QStringLiteral("failed"));
        return;
    }
    m_primary = static_cast<const unsigned char *>(data);
    m_primaryStride = stride;
    m_primarySize = QSize(width, height);
    {
        QMutexLocker lock(&m_frameMutex);
        m_frame = QImage(width, height, QImage::Format_RGB32);
        for (int y = 0; y < height; ++y)
            std::memcpy(m_frame.scanLine(y), m_primary + qsizetype(y) * stride, size_t(width) * 4);
    }
    const QSize size(width, height);
    QMetaObject::invokeMethod(this, [this, size] {
        m_frameSize = size;
        emit frameSizeChanged();
        emit frameUpdated(QRect(QPoint(), size));
    }, Qt::QueuedConnection);
}

void SpiceClientSession::onPrimaryDestroy()
{
    m_primary = nullptr; // keep showing the last picture until the next one
}

void SpiceClientSession::onInvalidate(int x, int y, int w, int h)
{
    if (!m_primary) return;
    const QRect r = QRect(x, y, w, h).intersected(QRect(QPoint(), m_primarySize));
    if (r.isEmpty()) return;
    {
        QMutexLocker lock(&m_frameMutex);
        if (m_frame.size() != m_primarySize) return;
        for (int row = r.top(); row <= r.bottom(); ++row)
            std::memcpy(m_frame.scanLine(row) + r.left() * 4,
                        m_primary + qsizetype(row) * m_primaryStride + r.left() * 4, size_t(r.width()) * 4);
    }
    emit frameUpdated(r);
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
    spice_main_channel_update_display_enabled(SPICE_MAIN_CHANNEL(m_mainChannel), 0, TRUE, FALSE);
    spice_main_channel_update_display(SPICE_MAIN_CHANNEL(m_mainChannel), 0, 0, 0,
                                      m_wantedSize.width(), m_wantedSize.height(), TRUE);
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
            if (m_clientMouse)
                spice_inputs_channel_position(inputs, x, y, 0, held);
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
