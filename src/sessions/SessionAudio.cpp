#include "SessionAudio.h"

#include <QAudioFormat>
#include <QAudioSink>
#include <QAudioSource>
#include <QCoreApplication>
#include <QMediaDevices>
#if __has_include(<QPermissions>)
#include <QPermissions>
#endif
#include <QTimer>

namespace {

QAudioFormat pcm16(int channels, int rate)
{
    QAudioFormat f;
    f.setChannelCount(channels);
    f.setSampleRate(rate);
    f.setSampleFormat(QAudioFormat::Int16);
    return f;
}

constexpr int kMaxQueueMs = 400; // more than this behind and we skip ahead

} // namespace

SessionAudio::SessionAudio(QObject *parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
{
    m_timer->setInterval(10);
    connect(m_timer, &QTimer::timeout, this, &SessionAudio::drain);
}

SessionAudio::~SessionAudio()
{
    stopRecording();
    stopPlayback();
}

void SessionAudio::startPlayback(int channels, int rate)
{
    stopPlayback();
    if (channels <= 0 || rate <= 0) return;
    const QAudioFormat format = pcm16(channels, rate);
    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull() || !device.isFormatSupported(format)) return;
    m_bytesPerSecond = format.bytesForDuration(1000000);
    m_sink = std::make_unique<QAudioSink>(device, format);
    m_sink->setBufferSize(format.bytesForDuration(120 * 1000));
    m_sink->setVolume(m_muted ? 0.0 : 1.0);
    m_out = m_sink->start();
    m_timer->start();
}

void SessionAudio::play(const QByteArray &pcm)
{
    if (!m_out) return;
    m_queue.append(pcm);
    const int max = m_bytesPerSecond * kMaxQueueMs / 1000;
    if (m_queue.size() > max) {
        // Behind (the computer slept, the network stalled): drop the oldest,
        // a whole number of frames, so sound stays in step with the picture.
        const int frame = m_sink->format().bytesPerFrame();
        int cut = m_queue.size() - max / 2;
        if (frame > 0) cut -= cut % frame;
        m_queue.remove(0, cut);
    }
    drain();
}

void SessionAudio::drain()
{
    if (!m_out || !m_sink) return;
    if (!m_queue.isEmpty()) {
        const qsizetype n = qMin<qsizetype>(m_queue.size(), m_sink->bytesFree());
        if (n > 0) {
            const qint64 written = m_out->write(m_queue.constData(), n);
            if (written > 0) m_queue.remove(0, written);
        }
    }
    const qsizetype waiting = m_queue.size() + (m_sink->bufferSize() - m_sink->bytesFree());
    m_delayMs = m_bytesPerSecond > 0 ? int(waiting * 1000 / m_bytesPerSecond) : 0;
}

void SessionAudio::stopPlayback()
{
    m_timer->stop();
    m_queue.clear();
    m_out = nullptr;
    if (m_sink) m_sink->stop();
    m_sink.reset();
    m_delayMs = 0;
}

void SessionAudio::setMuted(bool muted)
{
    m_muted = muted;
    if (m_sink) m_sink->setVolume(muted ? 0.0 : 1.0);
}

void SessionAudio::startRecording(int channels, int rate, std::function<void(const QByteArray &)> send)
{
    stopRecording();
    if (channels <= 0 || rate <= 0) return;
    m_recChannels = channels;
    m_recRate = rate;
    m_send = std::move(send);
#if __has_include(<QPermissions>) && QT_CONFIG(permissions)
    QMicrophonePermission permission;
    switch (qApp->checkPermission(permission)) {
    case Qt::PermissionStatus::Granted:
        break;
    case Qt::PermissionStatus::Undetermined:
        qApp->requestPermission(permission, this, [this](const QPermission &p) {
            if (p.status() == Qt::PermissionStatus::Granted && m_send) openMicrophone();
        });
        return;
    case Qt::PermissionStatus::Denied:
        return;
    }
#endif
    openMicrophone();
}

void SessionAudio::openMicrophone()
{
    const QAudioFormat format = pcm16(m_recChannels, m_recRate);
    const QAudioDevice device = QMediaDevices::defaultAudioInput();
    if (device.isNull() || !device.isFormatSupported(format)) return;
    m_source = std::make_unique<QAudioSource>(device, format);
    m_source->setBufferSize(format.bytesForDuration(60 * 1000));
    m_in = m_source->start();
    if (!m_in) return;
    connect(m_in, &QIODevice::readyRead, this, [this] {
        if (!m_in || !m_send) return;
        const QByteArray data = m_in->readAll();
        if (!data.isEmpty()) m_send(data);
    });
}

void SessionAudio::stopRecording()
{
    m_send = nullptr;
    if (m_in) disconnect(m_in, nullptr, this, nullptr);
    m_in = nullptr;
    if (m_source) m_source->stop();
    m_source.reset();
}
