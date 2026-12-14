#pragma once

#include <QFile>
#include <QVector>
#include <atomic>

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
    qreal pixelRatio() const override;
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
    // Files through the clipboard channel, when the server can take them
    // (Windows, xrdp, GNOME): Finder → paste on the remote side, and files
    // copied there → fetched here when you switch away to paste them.
    bool acceptsFiles() const override;
    void sendClipboardFiles(const QStringList &paths) override;
    void dropFiles(const QStringList &paths) override;
    void viewDeactivated() override;
    void setCurrentDisplay(int index) override;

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
    void onRemoteMonitors(const QVector<QRect> &monitors);    // the server's layout, in desktop pixels

    // Clipboard channel (cliprdr), called by FreeRDP's channel code
    unsigned onClipMonitorReady();
    unsigned onClipServerCaps(quint32 generalFlags);
    unsigned onClipServerFormats(const quint32 *ids, const QStringList &names);
    unsigned onClipFileContentsRequest(quint32 streamId, quint32 listIndex, quint32 flags, quint64 position,
                                       quint32 requested);
    unsigned onClipFileContentsResponse(bool ok, quint32 streamId, const quint8 *data, quint32 size);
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
    int wantedMonitors() const;
    QRect shownMonitor(int desktopWidth, int desktopHeight); // protocol thread, under m_frameMutex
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
    QSize m_requested;     // last size asked of the server (of each monitor)
    int m_previousWidth = 0; // ... and the width asked before that
    int m_requestedScale = 0; // ... and display scale
    qreal m_zoomScale = 1;    // zoomScalesRemote: the session's zoom, for the RDP thread (guarded by m_viewMutex)
    void zoomChanged() override;
    qint64 m_viewportChangedAt = 0;
    s_disp_client_context *m_disp = nullptr;
    // Several monitors: the window shows one of them, cut from the desktop.
    QVector<QRect> m_serverMonitors;      // as the server last described them (m_frameMutex)
    int m_shownCount = 1;                 // monitors told to the UI (m_frameMutex)
    std::atomic_int m_wantDisplay{0};     // the one the user picked
    std::atomic_bool m_redrawAll{false};  // picked another: copy all of it on the protocol thread
    std::atomic_int m_offsetX{0}, m_offsetY{0}; // where the shown monitor sits on the desktop
    bool m_dispReady = false;

    // clipboard: what we offer the server, and what we asked it for
    s_cliprdr_client_context *m_clip = nullptr;
    QMutex m_clipMutex;
    QString m_clipText;
    QImage m_clipImage;
    bool m_clipPending = false;   // the offer changed; announce it on the protocol thread
    bool m_clipReady = false;     // the server sent Monitor Ready
    quint32 m_clipAsked = 0;      // format id of our outstanding data request

    // files on the clipboard (all guarded by m_clipMutex)
    struct ClipFile {
        QString path;    // local
        QString name;    // relative, with backslashes, as the protocol wants
        bool dir = false;
        quint64 size = 0;
        qint64 mtime = 0; // seconds since the epoch
    };
    std::atomic_bool m_serverFileClip{false}; // the server's capabilities allow file streams
    QVector<ClipFile> m_clipFiles;            // offered to the server
    QStringList m_clipFilePaths;              // ... as the user picked them
    QFile m_serveFile;                        // the file the server is reading
    int m_serveIndex = -1;
    quint32 m_remoteFileFormat = 0;           // the server's FileGroupDescriptorW, while it has files
    QVector<ClipFile> m_remoteFiles;          // listed by the server (name, dir, size)
    bool m_remoteFilesWanted = false;         // fetch them on the protocol thread
    QStringList m_lastFetched;                // top-level paths we put on the Mac clipboard
    struct Fetch {
        bool active = false;
        int index = -1;
        quint64 position = 0;
        quint64 total = 0, done = 0;
        quint32 stream = 0;
        QString folder;
        QFile out;
        qint64 lastNotice = 0;
    } m_fetch;
    void startFetch();            // protocol thread
    void fetchNext();             // protocol thread, m_clipMutex held
    void finishFetch(const QString &error); // m_clipMutex held
    QString m_lastRemoteText;     // don't bounce the server's own text back to it

    QRect m_dirty;
    bool m_wasConnected = false;
};
