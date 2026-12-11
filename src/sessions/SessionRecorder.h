#pragma once

#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QStringDecoder>
#include <QTimer>
#include <QVideoFrame>

#include <memory>

class MacVideoWriter;
class Session;
class QMediaCaptureSession;
class QMediaRecorder;
class QVideoFrameInput;

// Records one session: a graphical one (VNC, RDP, SPICE) to a video file,
// a terminal (SSH, serial) to an asciinema recording (.cast), which replays
// as text and can be copied from. Files go to the Movies folder (Videos on
// Windows and Linux), in a Phosphor folder, named after the connection and
// the time.
//
// Made by the session page in QML; one recording at a time.
class SessionRecorder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(Session *session READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(int seconds READ seconds NOTIFY secondsChanged)
    Q_PROPERTY(QString lastFile READ lastFile NOTIFY finished)
    // Whether this build can record graphical sessions to video (on macOS
    // with AVFoundation, elsewhere with Qt's FFmpeg backend). Terminals
    // always record.
    Q_PROPERTY(bool videoAvailable READ videoAvailable CONSTANT)
public:
    explicit SessionRecorder(QObject *parent = nullptr);
    ~SessionRecorder() override;

    Session *session() const { return m_session; }
    void setSession(Session *session);
    bool recording() const { return m_recording; }
    int seconds() const { return m_seconds; }
    QString lastFile() const { return m_lastFile; }

    static bool videoAvailable();
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    // Opens the folder with the last recording, the file selected where
    // the system allows it.
    Q_INVOKABLE void showLastFile() const;

    // Where recordings go, and the name for one made now.
    static QString folder();
    static QString fileName(const QString &connectionName, const QString &extension);

signals:
    void sessionChanged();
    void recordingChanged();
    void secondsChanged();
    // path is empty when nothing was saved; error says why.
    void finished(const QString &path, const QString &error);

private:
    bool startVideo(QString *error);
    bool startCast(QString *error);
    void sendFrame();
    void writeCast(const char *kind, const QString &data);
    void finish(const QString &error);

    QPointer<Session> m_session;
    bool m_recording = false;
    int m_seconds = 0;
    QString m_path;
    QString m_lastFile;
    QElapsedTimer m_clock;
    QTimer m_tick;          // the seconds shown, and video frames

    // video
    QMediaCaptureSession *m_capture = nullptr;
    QMediaRecorder *m_recorder = nullptr;
    QVideoFrameInput *m_input = nullptr;
    // macOS: Qt's recorder there can't take the app's frames, so videos are
    // written with AVFoundation (MacVideoWriter) instead.
#if defined(Q_OS_MACOS)
    std::unique_ptr<MacVideoWriter> m_mac;
#endif
    bool m_video = false;   // recording a graphical session
    QSize m_size;           // of the video; the session's picture is fitted into it
    QVideoFrame m_lastFrame;
    QImage m_lastImage;     // the last picture, fitted to the video's size
    bool m_dirty = true;    // the picture changed since the last frame was made
    qint64 m_frameNumber = 0;
    QMetaObject::Connection m_frameConnection;
    QString m_error;

    // terminal
    QFile m_cast;
    QStringDecoder m_utf8{QStringDecoder::Utf8};
    QMetaObject::Connection m_castData, m_castSize;
};
