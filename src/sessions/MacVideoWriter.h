#pragma once

#include <QImage>
#include <QSize>
#include <QString>

#include <functional>

// Writes an H.264 video (MP4) on macOS with Apple's AVFoundation.
//
// Qt's own recorder can't be used there: Homebrew's Qt has only Apple's
// media backend on macOS, and that backend can't take frames from the app
// (QVideoFrameInput), so SessionRecorder uses this instead. Windows and
// Linux use Qt's FFmpeg backend.
//
// Frames are QImage::Format_RGB32 pictures of exactly the size given to
// open(), with their time in microseconds from the start; a frame that
// comes while the encoder is still busy is dropped, the next one shows
// the picture as it is by then.
class MacVideoWriter
{
public:
    MacVideoWriter();
    ~MacVideoWriter(); // finishes the file first, if that hasn't been done
    MacVideoWriter(const MacVideoWriter &) = delete;
    MacVideoWriter &operator=(const MacVideoWriter &) = delete;

    bool open(const QString &path, QSize size, int fps, QString *error);
    // False when the frame was dropped or the writer failed (see error()).
    bool write(const QImage &picture, qint64 microseconds);
    QString error() const;
    int framesWritten() const;

    // Closes the file. done runs on the thread that owns context once the
    // file is complete (ok) or failed (error), unless context is gone by
    // then.
    void finish(QObject *context, std::function<void(bool ok, const QString &error)> done);
    // The same, waiting for it: for when the app is closing.
    bool finishAndWait(QString *error);

private:
    struct Private;
    Private *d;
};
