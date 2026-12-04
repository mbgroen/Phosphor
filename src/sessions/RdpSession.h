#pragma once

#include "Session.h"

#include <QMutex>
#include <QQueue>
#include <QWaitCondition>
#include <atomic>
#include <thread>

struct rdp_freerdp;
struct rdp_context;
struct s_disp_client_context;
struct s_cliprdr_client_context;

// RDP session on top of FreeRDP 3. Like VncSession, the protocol runs on its
// own thread and input is queued to it.
//
// Covers what's needed for Windows and GNOME Remote Desktop, including
// GNOME "remote login": NLA/TLS/RDSTLS security, the graphics pipeline
// (H.264/AVC444, RemoteFX), server redirection, and resizing the remote
// desktop to the window (Display Control channel).
class RdpSession : public Session
{
    Q_OBJECT
public:
    RdpSession(const QVariantMap &connection, const QString &password, QObject *parent = nullptr);
    ~RdpSession() override;

    void start() override;
    void stop() override;
    void reconnect() override;
    bool needsUsername() const override { return true; }
    bool zoomScalesRemote() const override;

    void provideCredentials(const QString &username, const QString &password, bool remember) override;
    void cancelCredentials() override;
    void answerCertificate(int decision) override;

    void pointerEvent(int x, int y, int buttonMask) override;
    void keyEventEx(quint32 keysym, quint32 nativeScanCode, quint32 nativeVirtualKey,
                    const QString &text, bool down) override;
    void sendCtrlAltDel() override;
    void setViewportSize(const QSize &devicePixels, qreal devicePixelRatio) override;
    void sendClipboardText(const QString &text) override;
    bool acceptsClipboardImages() const override { return true; }
    void sendClipboardImage(const QImage &image) override;

    // FreeRDP callbacks (static trampolines in the .cpp), on the protocol thread
    bool onPreConnect(rdp_freerdp *instance);
    bool onPostConnect(rdp_freerdp *instance);
    void onPostDisconnect(rdp_freerdp *instance);
    bool onAuthenticate(char **username, char **password, char **domain, int reason);
    quint32 onVerifyCertificate(const char *host, quint16 port, const char *commonName, const char *subject,
                                const char *issuer, const char *fingerprint, quint32 flags,
                                const char *oldFingerprint);
    bool onBeginPaint();
    bool onEndPaint();
    bool onDesktopResize();
    void onChannelConnected(const char *name, void *iface);
    void onChannelDisconnected(const char *name, void *iface);
    void onPointer(const QImage &image, int hotX, int hotY); // null image = default arrow

    // Clipboard channel (cliprdr), called by FreeRDP's channel code
    unsigned onClipMonitorReady();
    unsigned onClipServerFormats(const quint32 *ids, int count);
    unsigned onClipDataRequest(quint32 format);
    unsigned onClipDataResponse(bool ok, const quint8 *data, quint32 size);

private:
    struct InputEvent {
        enum Kind { Mouse, Key, Unicode } kind;
        quint16 flags = 0;
        quint16 x = 0, y = 0;
        quint32 scancode = 0;
        bool down = false;
    };

    void run();
    bool connectOnce(int attempt, quint32 *error);
    void configure(rdp_context *context);
    bool waitForCredentials();
    void drainInput(rdp_context *context);
    void maybeResize();
    QSize desiredSize(int *scale) const;
    QString describeError(quint32 error, QString *outcome) const;
    void copyFrame(const QRect &dirty);
    bool clipboardEnabled() const;
    void announceClipboard(); // protocol thread: tell the server what we have

    std::thread m_thread;
    std::atomic_bool m_stop{false};
    std::atomic<rdp_context *> m_context{nullptr};
    void *m_wake = nullptr; // WinPR event that wakes the protocol loop for input

    QMutex m_inputMutex;
    QQueue<InputEvent> m_input;
    int m_lastButtons = 0;

    // credentials / certificate handshake with the UI thread
    QMutex m_promptMutex;
    QWaitCondition m_promptCond;
    bool m_promptReady = false;
    bool m_promptCancelled = false;
    int m_certDecision = 0;
    QString m_username;
    QString m_domain;
    QString m_password;
    bool m_passwordRejected = false;

    // remote desktop size
    mutable QMutex m_viewMutex;
    QSize m_viewport;      // device pixels
    qreal m_dpr = 1.0;
    QSize m_requested;     // last size asked of the server
    int m_requestedScale = 0; // ... and display scale
    qreal m_zoomScale = 1;    // the session's zoom, for the RDP thread (guarded by m_viewMutex)
    void zoomChanged() override;
    qint64 m_viewportChangedAt = 0;
    s_disp_client_context *m_disp = nullptr;
    bool m_dispReady = false;

    // clipboard: what we offer the server, and what we asked it for
    s_cliprdr_client_context *m_clip = nullptr;
    QMutex m_clipMutex;
    QString m_clipText;
    QImage m_clipImage;
    bool m_clipPending = false;   // the offer changed; announce it on the protocol thread
    bool m_clipReady = false;     // the server sent Monitor Ready
    quint32 m_clipAsked = 0;      // format id of our outstanding data request
    QString m_lastRemoteText;     // don't bounce the server's own text back to it

    QRect m_dirty;
    bool m_wasConnected = false;
};
