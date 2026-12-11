#pragma once

#include "Session.h"

#include <QByteArray>
#include <QMap>
#include <QPointer>
#include <QRect>
#include <QSize>
#include <QVector>
#include <atomic>
#include <memory>

class SessionAudio;

typedef struct _SpiceSession SpiceSession;
typedef struct _SpiceChannel SpiceChannel;
typedef struct _GCancellable GCancellable;

// SPICE session on spice-glib: the consoles of Proxmox, libvirt / virt-manager
// and oVirt virtual machines. spice-glib runs on its own loop (SpiceLoop);
// everything named m_spice*, m_*Channel and the input state below belongs to
// that loop and is only touched from there.
//
// Shows one of the guest's displays at a time, sends keyboard and mouse,
// plays its sound (and records the microphone when that's on), shares the
// clipboard and a folder, and makes the guest's screen match the window once
// the guest has the SPICE agent (spice-vdagent, or the Windows guest tools).
// A TLS certificate this computer doesn't vouch for is shown to the user, and
// once trusted its public key is what's checked from then on.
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
    void setCurrentDisplay(int index) override;
    void answerCertificate(int decision) override;

    // spice-glib signal handlers (trampolines in the .cpp), on the SPICE loop.
    void onChannelNew(SpiceChannel *channel);
    void onChannelEvent(SpiceChannel *channel, int event);
    void onPrimaryCreate(SpiceChannel *channel, int format, int width, int height, int stride, void *data);
    void onPrimaryDestroy(SpiceChannel *channel);
    void onInvalidate(SpiceChannel *channel, int x, int y, int w, int h);
    void onMonitors(SpiceChannel *channel);
    void onPlaybackStart(int format, int channels, int rate);
    void onPlaybackData(const void *data, int size);
    void onPlaybackStop();
    void onPlaybackDelay();
    void onPlaybackMute();
    void onRecordStart(int format, int channels, int rate);
    void onRecordStop();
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
    int wantedMonitors() const;
    void rebuildViews();           // SPICE loop
    void copyView(const QRect &r); // SPICE loop, frame mutex not held
    void askAboutCertificate();    // UI thread
    void certificateFetched(bool ok, const QVariantMap &info, const QString &error); // UI thread
    QByteArray spiceHost() const;
    int tlsConnectPort() const;
    QString certificateId() const;

    // A display channel (one per monitor on Windows guests; one for all
    // monitors on Linux guests, with the monitors as parts of its surface).
    struct Display
    {
        SpiceChannel *channel = nullptr;
        const unsigned char *primary = nullptr;
        int stride = 0;
        QSize size;
        QVector<QRect> monitors;
    };
    // What the window can show: one monitor.
    struct View
    {
        int channelId = 0;
        QRect rect;
        bool operator==(const View &o) const { return channelId == o.channelId && rect == o.rect; }
    };

    // UI thread
    QString m_password;
    bool m_wasConnected = false;
    std::atomic_bool m_stopping{false};
    std::atomic_bool m_agent{false}; // the guest's agent is running (set on the SPICE loop)
    SessionAudio *m_audio = nullptr; // a child, on the UI thread
    QByteArray m_pinnedKey;   // the TLS public key to accept (DER), set before open()
    QVariantMap m_pendingCert; // shown to the user, waiting for an answer
    QVariantMap m_trusted;    // a certificate trusted for this run only ("Only this time")
    bool m_certAsked = false; // asked once per connect
    std::shared_ptr<std::atomic_bool> m_fetchStop;

    // SPICE loop
    SpiceSession *m_spice = nullptr;
    SpiceChannel *m_mainChannel = nullptr;
    QMap<int, Display> m_displays; // by channel id
    QVector<View> m_views;
    int m_view = 0; // which of m_views is shown
    SpiceChannel *m_inputsChannel = nullptr;
    SpiceChannel *m_cursorChannel = nullptr;
    SpiceChannel *m_playbackChannel = nullptr;
    SpiceChannel *m_recordChannel = nullptr;
    SpiceChannel *m_webdavChannel = nullptr;
    bool m_opened = false;
    bool m_authFailed = false;
    bool m_tlsFailed = false;
    int m_lastX = -1, m_lastY = -1;
    int m_buttons = 0;
    bool m_clientMouse = true;
    QByteArray m_outgoingClipboard;
    QSize m_wantedSize; // in guest pixels; empty = leave the guest's size alone
    GCancellable *m_copyCancel = nullptr; // file copies under way; cancelled on close
};
