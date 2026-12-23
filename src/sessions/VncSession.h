#pragma once

#include "Session.h"
#include "core/AbortableSocket.h"

#include <QMutex>
#include <QQueue>
#include <QWaitCondition>
#include <atomic>
#include <memory>
#include <thread>

struct _rfbClient;
namespace VncRsaAes { class Relay; }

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
    void answerCertificate(int decision) override;
    // With "Resize the remote screen to the window": ask the server for a
    // desktop the size of the window (ExtendedDesktopSize), as RDP does.
    void setViewportSize(const QSize &devicePixels, qreal devicePixelRatio) override;

    // libvncclient callbacks (static trampolines in the .cpp)
    char *onGetPassword();
    void *onGetCredential(int type);
    bool onMallocFramebuffer(_rfbClient *client);
    void onFramebufferUpdate(int x, int y, int w, int h);
    void onFinishedUpdate();
    void onCursorShape(int xhot, int yhot, int w, int h, int bpp);
    void onCutText(const QByteArray &text, bool utf8);
    void onLog(const QString &line, bool error);
    bool onRsaAes(_rfbClient *client, quint32 type);

private:
    struct InputEvent {
        enum Kind { Pointer, Key, Clipboard } kind;
        int x = 0, y = 0, buttons = 0;
        quint32 keysym = 0;
        bool down = false;
        QString text;
    };

    void run();
    // Runs `fn` on the UI thread, unless another connection attempt has
    // started by then: news about the previous one must not be taken for the
    // new one's. Only for the protocol thread.
    template <typename F> void post(F fn)
    {
        QMetaObject::invokeMethod(this, [this, fn, attempt = m_attempt] {
            if (attempt == m_attempt) fn();
        }, Qt::QueuedConnection);
    }
    // Automatic sign-in, before libvncclient picks from the server's list.
    void preferRsaAes(_rfbClient *client, int count);
    void applySettings(_rfbClient *client);
    bool waitForCredentials(bool needUser);
    bool verifyServerKey(const QString &fingerprint, const QString &keyHash, int keyBits);
    // Shows the trust card and waits: 0 = don't connect, 1 = always, 2 = once.
    int askTrust(const QVariantMap &info);
    QString hostPortId() const; // "host:port", how trusted keys are filed
    // VeNCrypt: read the server's certificate and ask whether to trust it.
    // True when the next attempt should use it.
    bool trustCertificate();
    void drainInput(_rfbClient *client);
    void maybeResize(_rfbClient *client);
    bool sendWayvncEncodings(_rfbClient *client);
    QString classifyFailure(QString *outcome) const;
    // Our own cancellable connect (see run()); the socket is shut down by
    // abortSocket() when the user cancels or closes the session.
    qintptr connectSocket(const QByteArray &hostName, int port);
    void abortSocket();
    void releaseSocket();

    std::thread m_thread;
    std::atomic_bool m_stop{false};
    int m_attempt = 0; // counts start(); only changes while no protocol thread runs
    _rfbClient *m_client = nullptr;
    QByteArray m_encodings;   // libvncclient points into this
    AbortableSocket m_net; // the server connection

    QMutex m_inputMutex;
    QQueue<InputEvent> m_input;

    // the window, for resizing the remote desktop to it
    bool m_resizeRemote = false;
    QMutex m_viewMutex;
    QSize m_viewport;             // device pixels
    qreal m_dpr = 1.0;
    qint64 m_viewportChangedAt = 0;
    QSize m_requested;            // the last size we asked for (protocol thread)
    bool m_wayvnc = false;        // resize with screen id 0, sizes come as DesktopSize

    // credentials handshake with the UI thread
    QMutex m_credMutex;
    QWaitCondition m_credCond;
    bool m_credReady = false;
    bool m_credCancelled = false;
    bool m_needUsername = false;
    QString m_username;
    QString m_password;
    bool m_askedForPassword = false;

    // RSA-AES: the server key prompt, and the relay that encrypts the session
    int m_keyDecision = 0;
    bool m_keyAnswered = false;
    bool m_sentRsaCredentials = false; // the server may just hang up on a wrong password
    std::unique_ptr<VncRsaAes::Relay> m_relay;

    QRect m_dirty;
    QString m_lastError;
    bool m_wasConnected = false;
    bool m_authFailed = false;
    QList<int> m_offeredTypes;  // the sign-in methods the server listed
    bool m_certRefused = false;  // VeNCrypt: the server certificate couldn't be verified
    QString m_pinnedCert;        // ... so accept this one (a PEM file) instead
    QString m_onceCertFile;      // "only this time": removed when the session ends
    int m_selectedType = -1;     // the type libvncclient picked (from its log)
    bool m_preferRsaAes = false; // no VeNCrypt or TLS when the server also has RSA-AES
    bool m_noCommonType = false; // ... and none of them was one we allow
};
