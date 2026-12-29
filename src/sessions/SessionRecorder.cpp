#include "SessionRecorder.h"

#include "Session.h"
#include "terminal/Terminal.h"

#if defined(Q_OS_MACOS)
#include "MacVideoWriter.h"
#endif

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaCaptureSession>
#include <QMediaFormat>
#include <QMediaRecorder>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>
#include <QVideoFrameFormat>
#include <QVideoFrameInput>

namespace {

constexpr int kFps = 15;

#if !defined(Q_OS_MACOS)
// The first container and codec this computer can write, best first:
// H.264 in MP4 plays everywhere; the rest are fallbacks for builds of
// FFmpeg without an H.264 encoder.
QMediaFormat videoFormat()
{
    const struct { QMediaFormat::FileFormat file; QMediaFormat::VideoCodec codec; } candidates[] = {
        {QMediaFormat::MPEG4, QMediaFormat::VideoCodec::H264},
        {QMediaFormat::MPEG4, QMediaFormat::VideoCodec::H265},
        {QMediaFormat::WebM, QMediaFormat::VideoCodec::VP9},
        {QMediaFormat::WebM, QMediaFormat::VideoCodec::VP8},
        {QMediaFormat::MPEG4, QMediaFormat::VideoCodec::MPEG4},
        {QMediaFormat::Matroska, QMediaFormat::VideoCodec::MotionJPEG},
    };
    for (const auto &c : candidates) {
        QMediaFormat f(c.file);
        f.setVideoCodec(c.codec);
        f.setAudioCodec(QMediaFormat::AudioCodec::Unspecified);
        if (f.isSupported(QMediaFormat::Encode)) return f;
    }
    return QMediaFormat(QMediaFormat::UnspecifiedFormat);
}

QString extensionFor(const QMediaFormat &f)
{
    switch (f.fileFormat()) {
    case QMediaFormat::WebM: return QStringLiteral("webm");
    case QMediaFormat::Matroska: return QStringLiteral("mkv");
    default: return QStringLiteral("mp4");
    }
}
#endif

// Even sizes, which most encoders need; and no larger than 4K across, to
// keep files and the encoder's work in proportion.
QSize videoSize(QSize s)
{
    if (s.width() > 3840) s = s.scaled(3840, 3840 * s.height() / s.width(), Qt::KeepAspectRatio);
    return QSize(s.width() & ~1, s.height() & ~1);
}

} // namespace

SessionRecorder::SessionRecorder(QObject *parent)
    : QObject(parent)
{
    m_tick.setTimerType(Qt::PreciseTimer);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        if (m_video) sendFrame();
        const int s = int(m_clock.elapsed() / 1000);
        if (s != m_seconds) {
            m_seconds = s;
            emit secondsChanged();
        }
    });
}

SessionRecorder::~SessionRecorder()
{
    // Closing the session (or the window) while recording keeps what was
    // recorded so far.
    if (m_recording) {
        if (m_recorder) {
            m_recorder->stop();
#if defined(Q_OS_MACOS)
        } else if (m_mac) {
            m_mac->finishAndWait(nullptr);
#endif
        } else {
            m_cast.close();
        }
    }
}

void SessionRecorder::setSession(Session *session)
{
    if (session == m_session) return;
    if (m_recording) stop();
    m_session = session;
    emit sessionChanged();
    if (m_session)
        connect(m_session, &Session::statusChanged, this, [this] {
            // A session that ends ends its recording.
            if (m_recording && m_session && (m_session->status() == QLatin1String("closed")
                                             || m_session->status() == QLatin1String("failed")))
                stop();
        });
}

QString SessionRecorder::folder()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (base.isEmpty()) base = QDir::homePath();
    return base + QStringLiteral("/Phosphor");
}

QString SessionRecorder::fileName(const QString &connectionName, const QString &extension)
{
    // "Office PC 2026-12-11 10.42.07.mp4": sorts by time, no characters
    // that Windows or macOS refuse in a name.
    QString name = connectionName.trimmed();
    static const QString forbidden = QStringLiteral("\\/:*?\"<>|");
    for (QChar &c : name)
        if (forbidden.contains(c) || c.unicode() < 32) c = QLatin1Char('-');
    if (name.isEmpty()) name = QStringLiteral("Session");
    return QStringLiteral("%1 %2.%3").arg(name.left(80),
                                          QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss")),
                                          extension);
}

bool SessionRecorder::videoAvailable()
{
    return true;
}

void SessionRecorder::start()
{
    if (m_recording || !m_session) return;
    QString error;
    m_error.clear();
    if (!QDir().mkpath(folder())) {
        emit finished(QString(), tr("Couldn't make the folder %1.").arg(QDir::toNativeSeparators(folder())));
        return;
    }
    if (!m_session->terminal() && !videoAvailable()) {
        emit finished(QString(), tr("Recording video isn't possible on this computer yet."));
        return;
    }
    const bool ok = m_session->terminal() ? startCast(&error) : startVideo(&error);
    if (!ok) {
        emit finished(QString(), error);
        return;
    }
    m_recording = true;
    m_seconds = 0;
    m_clock.start();
    m_tick.start(m_video ? 1000 / kFps : 250);
    emit recordingChanged();
    emit secondsChanged();
}

void SessionRecorder::stop()
{
    if (!m_recording) return;
    m_tick.stop();
    if (m_recorder) {
        // Finished once the file is written (recorderStateChanged).
        m_recorder->stop();
        return;
    }
#if defined(Q_OS_MACOS)
    if (m_mac) {
        // Finished once the file is complete.
        m_mac->finish(this, [this](bool ok, const QString &error) {
            finish(ok ? QString() : error);
        });
        return;
    }
#endif
    // Terminal: the last bytes of a half character, and the file is done.
    const QString rest = m_utf8.decode(QByteArray());
    if (!rest.isEmpty()) writeCast("o", rest);
    disconnect(m_castData);
    disconnect(m_castSize);
    m_cast.close();
    finish(QString());
}

void SessionRecorder::finish(const QString &error)
{
    m_tick.stop();
    const QString path = m_path;
    const bool saved = error.isEmpty() && QFileInfo(path).size() > 0;
    if (!saved && QFileInfo::exists(path)) QFile::remove(path);
    disconnect(m_frameConnection);
    if (m_capture) {
        m_capture->deleteLater();
        m_capture = nullptr;
    }
    if (m_recorder) {
        m_recorder->deleteLater();
        m_recorder = nullptr;
    }
    if (m_input) {
        m_input->deleteLater();
        m_input = nullptr;
    }
#if defined(Q_OS_MACOS)
    m_mac.reset();
#endif
    m_video = false;
    m_lastFrame = QVideoFrame();
    m_lastImage = QImage();
    m_recording = false;
    if (saved) m_lastFile = path;
    emit recordingChanged();
    emit finished(saved ? path : QString(),
                  saved ? QString() : (error.isEmpty() ? tr("Nothing was recorded.") : error));
}

// ------------------------------------------------------------------ video

bool SessionRecorder::startVideo(QString *error)
{
    const QSize frame(m_session->frameWidth(), m_session->frameHeight());
    if (frame.isEmpty()) {
        *error = tr("There's no picture to record yet.");
        return false;
    }
#if defined(Q_OS_MACOS)
    const QString extension = QStringLiteral("mp4"); // H.264, always there on a Mac
#else
    const QMediaFormat format = videoFormat();
    if (format.fileFormat() == QMediaFormat::UnspecifiedFormat) {
        *error = tr("This computer can't write video files.");
        return false;
    }
    const QString extension = extensionFor(format);
#endif
    m_size = videoSize(frame);
    m_path = folder() + QLatin1Char('/') + fileName(m_session->name(), extension);
    m_dirty = true;
    m_frameNumber = 0;
    m_lastImage = QImage();
    m_clock.invalidate(); // the first frame is at 0; start() starts the clock

#if defined(Q_OS_MACOS)
    m_mac = std::make_unique<MacVideoWriter>();
    if (!m_mac->open(m_path, m_size, kFps, error)) {
        m_mac.reset();
        return false;
    }
#else
#ifdef PHOSPHOR_DISTRO_PACKAGE
    // No format up front: the recorder takes it from the first frame. Told in
    // advance, Qt 6.8.2 (Debian 13) never gets ready for a frame and the video
    // stays empty.
    m_input = new QVideoFrameInput(this);
#else
    QVideoFrameFormat frameFormat(m_size, QVideoFrameFormat::Format_BGRX8888);
    frameFormat.setStreamFrameRate(kFps);
    m_input = new QVideoFrameInput(frameFormat, this);
#endif
    m_recorder = new QMediaRecorder(this);
    m_capture = new QMediaCaptureSession(this);
    m_capture->setVideoFrameInput(m_input);
    m_capture->setRecorder(m_recorder);
    m_recorder->setMediaFormat(format);
    m_recorder->setQuality(QMediaRecorder::HighQuality);
    m_recorder->setVideoFrameRate(kFps);
    m_recorder->setVideoResolution(m_size);
    m_recorder->setOutputLocation(QUrl::fromLocalFile(m_path));

    connect(m_recorder, &QMediaRecorder::errorOccurred, this, [this](QMediaRecorder::Error, const QString &text) {
        m_error = text.isEmpty() ? tr("The recording stopped with an error.") : text;
        if (m_recorder->recorderState() == QMediaRecorder::StoppedState) finish(m_error);
        else m_recorder->stop();
    });
    connect(m_recorder, &QMediaRecorder::recorderStateChanged, this, [this](QMediaRecorder::RecorderState state) {
        if (state == QMediaRecorder::StoppedState && m_recording) finish(m_error);
    });
    m_recorder->record();
#endif
    m_frameConnection = connect(m_session, &Session::frameUpdated, this, [this] { m_dirty = true; },
                                Qt::QueuedConnection);
    m_video = true;
    sendFrame();
    return true;
}

// One frame per tick, at a steady rate; the picture is only copied again
// when it changed, otherwise the last frame repeats (cheap: shared data).
void SessionRecorder::sendFrame()
{
    if (!m_session || !m_video) return;
    if (m_dirty || m_lastImage.isNull()) {
        m_dirty = false;
        QImage picture = m_session->snapshotImage();
        if (picture.isNull()) return;
        if (picture.size() != m_size || picture.format() != QImage::Format_RGB32) {
            // The window (and so the remote screen) changed size, or another
            // monitor is shown: fit it into the video's size, on black.
            QImage canvas(m_size, QImage::Format_RGB32);
            canvas.fill(Qt::black);
            QPainter p(&canvas);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            const QSize fitted = picture.size().scaled(m_size, Qt::KeepAspectRatio);
            p.drawImage(QRect(QPoint((m_size.width() - fitted.width()) / 2, (m_size.height() - fitted.height()) / 2), fitted),
                        picture);
            p.end();
            picture = canvas;
        }
        m_lastImage = picture;
        if (m_input) m_lastFrame = QVideoFrame(picture);
    }
    // Timestamps from the clock, so the video plays at the real speed even
    // when a frame is dropped.
    const qint64 now = m_clock.isValid() ? m_clock.nsecsElapsed() / 1000 : 0;
#if defined(Q_OS_MACOS)
    if (m_mac) {
        if (m_mac->write(m_lastImage, now)) ++m_frameNumber;
        return;
    }
#endif
    if (!m_input) return;
    QVideoFrame frame = m_lastFrame;
    frame.setStartTime(now);
    frame.setEndTime(now + 1000000 / kFps);
    if (m_input->sendVideoFrame(frame)) ++m_frameNumber;
}

// --------------------------------------------------------------- terminal

bool SessionRecorder::startCast(QString *error)
{
    Terminal *term = m_session->terminal();
    m_path = folder() + QLatin1Char('/') + fileName(m_session->name(), QStringLiteral("cast"));
    m_cast.setFileName(m_path);
    if (!m_cast.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = tr("Couldn't write %1.").arg(QDir::toNativeSeparators(m_path));
        return false;
    }
    m_clock.start();
    // asciicast v2: a header, then one [time, kind, data] line per event.
    const QJsonObject header{
        {"version", 2},
        {"width", term->cols()},
        {"height", term->rows()},
        {"timestamp", QDateTime::currentSecsSinceEpoch()},
        {"title", m_session->name()},
        {"env", QJsonObject{{"TERM", "xterm-256color"}}},
    };
    m_cast.write(QJsonDocument(header).toJson(QJsonDocument::Compact) + '\n');

    // What's on the screen now, so the recording doesn't start blank.
    QString screen = QStringLiteral("\x1b[2J\x1b[H");
    for (int row = 0; row < term->rows(); ++row) {
        if (row) screen += QStringLiteral("\r\n");
        screen += term->screenRowText(row);
    }
    const QPoint cursor = term->cursor();
    screen += QStringLiteral("\x1b[%1;%2H").arg(cursor.y() + 1).arg(cursor.x() + 1);
    writeCast("o", screen);

    m_utf8.resetState();
    m_castData = connect(term, &Terminal::received, this, [this](const QByteArray &bytes) {
        // A character can be split between two packets; the decoder keeps
        // the first half until the rest arrives.
        const QString text = m_utf8.decode(bytes);
        if (!text.isEmpty()) writeCast("o", text);
    });
    m_castSize = connect(term, &Terminal::sizeChanged, this, [this, term] {
        writeCast("r", QStringLiteral("%1x%2").arg(term->cols()).arg(term->rows()));
    });
    return true;
}

void SessionRecorder::writeCast(const char *kind, const QString &data)
{
    const double t = m_clock.nsecsElapsed() / 1e9;
    const QJsonArray event{QJsonValue(qRound64(t * 1e6) / 1e6), QString::fromLatin1(kind), data};
    m_cast.write(QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n');
}

// ------------------------------------------------------------------ show

void SessionRecorder::showLastFile() const
{
    if (m_lastFile.isEmpty()) return;
    const QString path = QDir::toNativeSeparators(m_lastFile);
#if defined(Q_OS_MACOS)
    if (QProcess::startDetached(QStringLiteral("/usr/bin/open"), {QStringLiteral("-R"), path})) return;
#elif defined(Q_OS_WIN)
    if (QProcess::startDetached(QStringLiteral("explorer.exe"), {QStringLiteral("/select,") + path})) return;
#endif
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_lastFile).absolutePath()));
}
