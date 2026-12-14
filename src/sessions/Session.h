#pragma once

#include <QPointer>

#include <QImage>
#include <QMutex>
#include <QObject>
#include <QRect>
#include <QVariantMap>

class Terminal;

// One open remote session. Protocol implementations (VNC, later RDP and SSH)
// subclass this; RemoteView draws any Session that has a framebuffer.
class Session : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString sessionId READ sessionId CONSTANT)
    Q_PROPERTY(QString connectionId READ connectionId CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString host READ host CONSTANT)
    Q_PROPERTY(QString proto READ proto CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString message READ message NOTIFY statusChanged)
    Q_PROPERTY(QString serverName READ serverName NOTIFY frameSizeChanged)
    Q_PROPERTY(int frameWidth READ frameWidth NOTIFY frameSizeChanged)
    Q_PROPERTY(int frameHeight READ frameHeight NOTIFY frameSizeChanged)
    Q_PROPERTY(bool viewOnly READ viewOnly WRITE setViewOnly NOTIFY optionsChanged)
    // How large the remote screen is shown: 0 = fit the window, otherwise
    // remote pixels per point (1 = 100%). Remembered per connection.
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY optionsChanged)
    Q_PROPERTY(bool scaleToFit READ scaleToFit NOTIFY optionsChanged)
    // Remote pixels per point at 100%: 2 for an RDP desktop drawn at the
    // Mac's full Retina resolution, so 100% looks the size Fit does.
    Q_PROPERTY(qreal pixelRatio READ pixelRatio NOTIFY frameSizeChanged)
    // True when zoom asks the remote computer to draw everything larger (an
    // RDP option, for Windows) instead of enlarging the picture.
    Q_PROPERTY(bool zoomScalesRemote READ zoomScalesRemote CONSTANT)
    Q_PROPERTY(bool needsUsername READ needsUsername NOTIFY credentialsRequested)
    Q_PROPERTY(QString prompt READ prompt NOTIFY statusChanged)
    Q_PROPERTY(QVariantMap connection READ connection CONSTANT)
    Q_PROPERTY(QVariantMap certificate READ certificate NOTIFY certificateRequested)
    // What the sign-in card asks for: password, passphrase (SSH key) or answer (SSH keyboard-interactive).
    Q_PROPERTY(QString askKind READ askKind NOTIFY credentialsRequested)
    // SSH: the remote file browser (FileBrowser), null for other protocols.
    Q_PROPERTY(QObject *files READ filesObject CONSTANT)
    // A second, files-only connection beside this one (SFTP beside a remote
    // session), once the user opens its Files panel.
    Q_PROPERTY(Session *filesSession READ filesSession NOTIFY filesSessionChanged)
    // The SSH connection this one goes through ("Connect through" a jump
    // host), while it's being set up or asks something; null without one.
    Q_PROPERTY(Session *tunnelSession READ tunnelSession CONSTANT)
    // Remote screens: more than one when the computer has several monitors
    // (SPICE); the window shows one of them at a time.
    Q_PROPERTY(int displayCount READ displayCount NOTIFY displaysChanged)
    Q_PROPERTY(int currentDisplay READ currentDisplay WRITE setCurrentDisplay NOTIFY displaysChanged)

public:
    enum class Status { Connecting, Authenticating, Connected, Failed, Closed, Unsupported };
    Q_ENUM(Status)

    Session(const QVariantMap &connection, QObject *parent = nullptr);
    ~Session() override;

    QString sessionId() const { return m_sessionId; }
    QString connectionId() const { return m_connection.value("id").toString(); }
    QString name() const { return m_connection.value("name").toString(); }
    QString host() const { return m_connection.value("host").toString(); }
    QString proto() const { return m_connection.value("proto").toString(); }
    QVariantMap connection() const { return m_connection; }

    QString status() const;
    Status statusValue() const { return m_status; }
    QString message() const { return m_message; }
    // How the session ended, for the history log.
    QString outcome() const { return m_outcome; }

    QString serverName() const { return m_serverName; }
    // What kind of computer the server turned out to be ("macOS", "linux",
    // "raspberryPi", "windows"), when it gives that away; empty if unknown.
    QString detectedSystem() const { return m_detectedSystem; }
    int frameWidth() const { return m_frameSize.width(); }
    int frameHeight() const { return m_frameSize.height(); }

    bool viewOnly() const { return m_viewOnly; }
    void setViewOnly(bool v);
    qreal zoom() const { return m_zoom; }
    void setZoom(qreal z);
    bool scaleToFit() const { return m_zoom <= 0 || zoomScalesRemote(); }
    virtual qreal pixelRatio() const { return 1.0; }
    virtual bool zoomScalesRemote() const { return false; }
    virtual bool needsUsername() const { return false; }
    // While Authenticating: "credentials" (sign-in card) or "certificate"
    // (the server's identity needs the user's OK).
    QString prompt() const { return m_prompt; }
    QVariantMap certificate() const { return m_certificate; }
    QString askKind() const { return m_askKind; }
    int displayCount() const { return m_displayCount; }
    int currentDisplay() const { return m_currentDisplay; }
    virtual void setCurrentDisplay(int index) { Q_UNUSED(index) }

    virtual void start() = 0;
    Q_INVOKABLE virtual void stop() = 0;
    Q_INVOKABLE virtual void reconnect() {}

    // Called by the UI after credentialsRequested().
    Q_INVOKABLE virtual void provideCredentials(const QString &username, const QString &password, bool remember);
    Q_INVOKABLE virtual void cancelCredentials() { stop(); }
    // Answer to certificateRequested(): 0 = don't connect, 1 = trust always, 2 = only this time.
    Q_INVOKABLE virtual void answerCertificate(int decision) { Q_UNUSED(decision) }

    // Input from the view, in framebuffer coordinates.
    virtual void pointerEvent(int x, int y, int buttonMask) { Q_UNUSED(x) Q_UNUSED(y) Q_UNUSED(buttonMask) }
    virtual void keyEvent(quint32 keysym, bool down) { Q_UNUSED(keysym) Q_UNUSED(down) }
    // Same, with the platform's own key codes for protocols that send
    // physical keys (RDP). Defaults to keyEvent().
    virtual void keyEventEx(quint32 keysym, quint32 nativeScanCode, quint32 nativeVirtualKey,
                            const QString &text, bool down)
    {
        Q_UNUSED(nativeScanCode) Q_UNUSED(nativeVirtualKey) Q_UNUSED(text)
        keyEvent(keysym, down);
    }
    // The size the remote screen is shown at, in device pixels, so protocols
    // that can resize the remote desktop (RDP) can match the window.
    virtual void setViewportSize(const QSize &devicePixels, qreal devicePixelRatio)
    {
        Q_UNUSED(devicePixels) Q_UNUSED(devicePixelRatio)
    }
    Q_INVOKABLE virtual void sendCtrlAltDel() {}
    virtual void sendClipboardText(const QString &text) { Q_UNUSED(text) }
    // Protocols that can carry pictures (RDP) take them too.
    virtual bool acceptsClipboardImages() const { return false; }
    virtual void sendClipboardImage(const QImage &image) { Q_UNUSED(image) }
    // Files from this computer, as local paths: dragged onto the window
    // (dropFiles) or copied in Finder (sendClipboardFiles). acceptsFiles()
    // says whether a drop would go anywhere right now.
    virtual bool acceptsFiles() const { return false; }
    virtual void dropFiles(const QStringList &paths) { Q_UNUSED(paths) }
    virtual void sendClipboardFiles(const QStringList &paths) { Q_UNUSED(paths) }
    // The view lost focus (the user switched to another app or session).
    virtual void viewDeactivated() {}

    // Text sessions (SSH, serial) have a terminal instead of a framebuffer.
    virtual Terminal *terminal() const { return nullptr; }
    // From the terminal view: its size in character cells.
    virtual void setTerminalSize(int rows, int cols) { Q_UNUSED(rows) Q_UNUSED(cols) }
    // Serial: hold the line low for a moment (a "break"), which some
    // equipment uses to enter its boot monitor.
    Q_INVOKABLE virtual void sendBreak() {}
    virtual QObject *filesObject() const { return nullptr; }
    Session *filesSession() const { return m_filesSession; }
    // Connect through `tunnel`, an SSH session that forwards to this one's
    // computer (set before start()). It's started when this one starts.
    void setTunnel(Session *tunnel) { m_tunnel = tunnel; }
    Session *tunnelSession() const { return m_tunnel; }
    // A reason this session can't start (its jump host was deleted, say).
    void setStartError(const QString &error) { m_startError = error; }
    // A tunnel: its local ports, one per forwarded target, once connected.
    virtual QList<int> forwardedPorts() const { return {}; }
    void setFilesSession(Session *s) { m_filesSession = s; emit filesSessionChanged(); }
    // A picture of the session for the sidebar and the connection card.
    virtual QImage snapshotImage()
    {
        QMutexLocker lock(&m_frameMutex);
        return m_frame.copy();
    }

    // The view locks the framebuffer while uploading it to the GPU.
    QMutex &frameMutex() { return m_frameMutex; }
    const QImage &frameImage() const { return m_frame; }

signals:
    void statusChanged();
    void frameSizeChanged();
    void frameUpdated(const QRect &dirty);
    void cursorChanged(const QImage &image, int hotX, int hotY);
    void remoteClipboard(const QString &text);
    void remoteClipboardImage(const QImage &image);
    // Files copied on the remote side, fetched into local paths: they go on
    // this computer's clipboard so Finder can paste them.
    void remoteClipboardFiles(const QStringList &paths);
    // How a file transfer is going, for a short line over the session.
    // progress: 0…1 while copying, -1 when unknown, 1 with done = true at the end.
    void fileNotice(const QString &text, qreal progress, bool done);
    void optionsChanged();
    void credentialsRequested();
    void certificateRequested();
    void passwordToRemember(const QString &connectionId, const QString &username, const QString &password);
    void finished();
    void filesSessionChanged();
    void displaysChanged();

protected:
    void setStatus(Status s, const QString &message = {}, const QString &outcome = {});

    QVariantMap m_connection;
    QString m_sessionId;
    Status m_status = Status::Connecting;
    QString m_message;
    QString m_outcome;
    QString m_serverName;
    QString m_detectedSystem;
    QSize m_frameSize;
    QImage m_frame;               // guarded by m_frameMutex
    QMutex m_frameMutex;
    bool m_viewOnly = false;
    qreal m_zoom = 0; // see the zoom property
    // The zoom saved for this connection, else `fallback`.
    void loadZoom(qreal fallback);
    // Called after the zoom changed (UI thread).
    virtual void zoomChanged() {}
    QString m_prompt = QStringLiteral("credentials");
    QVariantMap m_certificate;
    QString m_askKind = QStringLiteral("password");
    QPointer<Session> m_filesSession;
    int m_displayCount = 1;
    int m_currentDisplay = 0;

    // Through a jump host: call at the start of start(). True means wait:
    // the tunnel is still connecting, and start() runs again once it's up.
    bool holdForTunnel();
    // Where to connect: the tunnel's local end, or the computer itself.
    QByteArray connectHost() const;
    // The local port for the tunnel's `index`th target, or `port` without a tunnel.
    int connectPort(int index, int port) const;
    bool throughTunnel() const { return !m_tunnelPorts.isEmpty(); }
    // "The jump host couldn't reach this computer", for the error messages.
    QString unreachableThroughTunnel() const;
    QPointer<Session> m_tunnel;
    QList<int> m_tunnelPorts;
private:
    bool m_waitingForTunnel = false;
    bool m_tunnelStarted = false;
    bool m_tunnelHooked = false;
    QString m_startError;
};

// Placeholder for protocols that are not wired up yet.
class UnsupportedSession : public Session
{
    Q_OBJECT
public:
    using Session::Session;
    void start() override;
    void stop() override;
};
