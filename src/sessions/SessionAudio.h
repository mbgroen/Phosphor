#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <atomic>
#include <functional>
#include <memory>

class QAudioSink;
class QAudioSource;
class QIODevice;
class QTimer;

// Sound for a session (SPICE), on the UI thread: plays what the virtual
// machine sends (16-bit PCM) and, when asked, records this computer's
// microphone for it. spice-glib decodes; Qt Multimedia talks to the sound
// card, so no GStreamer plugins have to ship with Phosphor.
class SessionAudio : public QObject
{
    Q_OBJECT
public:
    explicit SessionAudio(QObject *parent = nullptr);
    ~SessionAudio() override;

    void startPlayback(int channels, int rate);
    void play(const QByteArray &pcm);
    void stopPlayback();
    void setMuted(bool muted);
    // How much sound is waiting to be heard, for the guest's lip sync.
    int delayMs() const { return m_delayMs; }

    // Calls `send` with recorded PCM in the same format, until stopRecording().
    void startRecording(int channels, int rate, std::function<void(const QByteArray &)> send);
    void stopRecording();

private:
    void drain();
    void openMicrophone();

    std::unique_ptr<QAudioSink> m_sink;
    QIODevice *m_out = nullptr;
    QByteArray m_queue;
    QTimer *m_timer = nullptr;
    int m_bytesPerSecond = 0;
    bool m_muted = false;
    std::atomic_int m_delayMs{0};

    std::unique_ptr<QAudioSource> m_source;
    QPointer<QIODevice> m_in;
    int m_recChannels = 0, m_recRate = 0;
    std::function<void(const QByteArray &)> m_send;
};
