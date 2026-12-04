#pragma once

#include "Session.h"

#include <QByteArray>
#include <QSize>
#include <atomic>

typedef struct _SpiceSession SpiceSession;
typedef struct _SpiceChannel SpiceChannel;
typedef struct _GCancellable GCancellable;

// SPICE session on spice-glib: the consoles of Proxmox, libvirt / virt-manager
// and oVirt virtual machines. spice-glib runs on its own loop (SpiceLoop);
// everything named m_spice*, m_*Channel and the input state below belongs to
// that loop and is only touched from there.
//
// Shows display 0, sends keyboard and mouse, shares the clipboard and makes
// the guest's screen match the window once the guest has the SPICE agent
// (spice-vdagent, or the Windows guest tools).
class SpiceClientSession : public Session
{
    Q_OBJECT
public:
    SpiceClientSession(const QVariantMap &connection, const QString &password, QObject *parent = nullptr);
    ~SpiceClientSession() override;

    void start() override;
    void stop() override;
    void reconnect() override;

    void provideCredentials(const QString &username, const QString &password, bool remember) override;

    void pointerEvent(int x, int y, int buttonMask) override;
    void keyEventEx(quint32 keysym, quint32 nativeScanCode, quint32 nativeVirtualKey,
                    const QString &text, bool down) override;
    void setViewportSize(const QSize &devicePixels, qreal devicePixelRatio) override;
    void sendCtrlAltDel() override;
    void sendClipboardText(const QString &text) override;
    // Through the agent, into the guest's Downloads folder (Linux) or its
    // desktop (Windows guest tools).
    bool acceptsFiles() const override { return m_agent && !m_viewOnly; }
    void dropFiles(const QStringList &paths) override;

    // spice-glib signal handlers (trampolines in the .cpp), on the SPICE loop.
    void onChannelNew(SpiceChannel *channel);
    void onChannelEvent(SpiceChannel *channel, int event);
    void onPrimaryCreate(int format, int width, int height, int stride, void *data);
    void onPrimaryDestroy();
    void onInvalidate(int x, int y, int w, int h);
    void onCursor(SpiceChannel *channel);
    void onCursorHide();
    void onAgentChanged();
    void onMouseModeChanged();
    void onNameChanged();
    bool onClipboardGrab(unsigned selection, const unsigned *types, unsigned count);
    void onClipboardData(unsigned selection, unsigned type, const void *data, unsigned size);
    bool onClipboardRequest(unsigned selection, unsigned type);

private:
    void open();   // SPICE loop
    void close();  // SPICE loop
    void fail(const QString &message, const QString &outcome); // any thread
    void applyMonitorSize(); // SPICE loop
    bool option(const char *key, bool fallback) const;

    // UI thread
    QString m_password;
    bool m_wasConnected = false;
    std::atomic_bool m_stopping{false};
    std::atomic_bool m_agent{false}; // the guest's agent is running (set on the SPICE loop)

    // SPICE loop
    SpiceSession *m_spice = nullptr;
    SpiceChannel *m_mainChannel = nullptr;
    SpiceChannel *m_displayChannel = nullptr;
    SpiceChannel *m_inputsChannel = nullptr;
    SpiceChannel *m_cursorChannel = nullptr;
    bool m_opened = false;
    bool m_authFailed = false;
    const unsigned char *m_primary = nullptr;
    int m_primaryStride = 0;
    QSize m_primarySize;
    int m_lastX = -1, m_lastY = -1;
    int m_buttons = 0;
    bool m_clientMouse = true;
    QByteArray m_outgoingClipboard;
    QSize m_wantedSize; // in guest pixels; empty = leave the guest's size alone
    GCancellable *m_copyCancel = nullptr; // file copies under way; cancelled on close
};
