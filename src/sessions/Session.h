#pragma once

#include <QImage>
#include <QMutex>
#include <QObject>
#include <QRect>
#include <QVariantMap>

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
    Q_PROPERTY(bool scaleToFit READ scaleToFit WRITE setScaleToFit NOTIFY optionsChanged)
    Q_PROPERTY(bool needsUsername READ needsUsername NOTIFY credentialsRequested)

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
    int frameWidth() const { return m_frameSize.width(); }
    int frameHeight() const { return m_frameSize.height(); }

    bool viewOnly() const { return m_viewOnly; }
    void setViewOnly(bool v);
    bool scaleToFit() const { return m_scaleToFit; }
    void setScaleToFit(bool v);
    virtual bool needsUsername() const { return false; }

    virtual void start() = 0;
    Q_INVOKABLE virtual void stop() = 0;
    Q_INVOKABLE virtual void reconnect() {}

    // Called by the UI after credentialsRequested().
    Q_INVOKABLE virtual void provideCredentials(const QString &username, const QString &password, bool remember);
    Q_INVOKABLE virtual void cancelCredentials() { stop(); }

    // Input from the view, in framebuffer coordinates.
    virtual void pointerEvent(int x, int y, int buttonMask) { Q_UNUSED(x) Q_UNUSED(y) Q_UNUSED(buttonMask) }
    virtual void keyEvent(quint32 keysym, bool down) { Q_UNUSED(keysym) Q_UNUSED(down) }
    Q_INVOKABLE virtual void sendCtrlAltDel() {}
    virtual void sendClipboardText(const QString &text) { Q_UNUSED(text) }

    // The view locks the framebuffer while uploading it to the GPU.
    QMutex &frameMutex() { return m_frameMutex; }
    const QImage &frameImage() const { return m_frame; }

signals:
    void statusChanged();
    void frameSizeChanged();
    void frameUpdated(const QRect &dirty);
    void cursorChanged(const QImage &image, int hotX, int hotY);
    void remoteClipboard(const QString &text);
    void optionsChanged();
    void credentialsRequested();
    void passwordToRemember(const QString &connectionId, const QString &username, const QString &password);
    void finished();

protected:
    void setStatus(Status s, const QString &message = {}, const QString &outcome = {});

    QVariantMap m_connection;
    QString m_sessionId;
    Status m_status = Status::Connecting;
    QString m_message;
    QString m_outcome;
    QString m_serverName;
    QSize m_frameSize;
    QImage m_frame;               // guarded by m_frameMutex
    QMutex m_frameMutex;
    bool m_viewOnly = false;
    bool m_scaleToFit = true;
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
