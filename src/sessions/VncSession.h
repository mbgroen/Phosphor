#pragma once

#include "Session.h"

#include <QMutex>
#include <QQueue>
#include <QWaitCondition>
#include <atomic>
#include <thread>

struct _rfbClient;

// VNC session on top of libvncclient. The protocol runs on its own thread;
// input from the UI is queued and sent from that thread, so the socket is
// only ever touched by one thread.
class VncSession : public Session
{
    Q_OBJECT
public:
    VncSession(const QVariantMap &connection, const QString &password, QObject *parent = nullptr);
    ~VncSession() override;

    void start() override;
    void stop() override;
    void reconnect() override;
    bool needsUsername() const override { return m_needUsername; }

    void provideCredentials(const QString &username, const QString &password, bool remember) override;
    void cancelCredentials() override;

    void pointerEvent(int x, int y, int buttonMask) override;
    void keyEvent(quint32 keysym, bool down) override;
    void sendCtrlAltDel() override;
    void sendClipboardText(const QString &text) override;

    // libvncclient callbacks (static trampolines in the .cpp)
    char *onGetPassword();
    void *onGetCredential(int type);
    bool onMallocFramebuffer(_rfbClient *client);
    void onFramebufferUpdate(int x, int y, int w, int h);
    void onFinishedUpdate();
    void onCursorShape(int xhot, int yhot, int w, int h, int bpp);
    void onCutText(const QByteArray &text, bool utf8);
    void onLog(const QString &line, bool error);

private:
    struct InputEvent {
        enum Kind { Pointer, Key, Clipboard } kind;
        int x = 0, y = 0, buttons = 0;
        quint32 keysym = 0;
        bool down = false;
        QString text;
    };

    void run();
    void applySettings(_rfbClient *client);
    bool waitForCredentials(bool needUser);
    void drainInput(_rfbClient *client);
    QString classifyFailure(QString *outcome) const;

    std::thread m_thread;
    std::atomic_bool m_stop{false};
    _rfbClient *m_client = nullptr;

    QMutex m_inputMutex;
    QQueue<InputEvent> m_input;

    // credentials handshake with the UI thread
    QMutex m_credMutex;
    QWaitCondition m_credCond;
    bool m_credReady = false;
    bool m_credCancelled = false;
    bool m_needUsername = false;
    QString m_username;
    QString m_password;
    bool m_askedForPassword = false;

    QRect m_dirty;
    QString m_lastError;
    bool m_wasConnected = false;
    bool m_authFailed = false;
};
