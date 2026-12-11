#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>

class Terminal;

// Plays a terminal recording (asciicast, .cast: what Phosphor records for
// SSH and serial sessions, and what the asciinema tool writes) into its own
// terminal screen, shown by a TerminalView. Reads asciicast version 2 and 3.
//
// Times are in seconds. With shortenPauses on, a pause in the recording
// lasts at most a couple of seconds (or the recording's own idle limit),
// so a long session doesn't play mostly nothing; duration and position
// are then in that shortened time.
class CastPlayer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *terminal READ terminalObject CONSTANT)
    Q_PROPERTY(QString path READ path NOTIFY loadedChanged)
    Q_PROPERTY(QString title READ title NOTIFY loadedChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(QString error READ error NOTIFY loadedChanged)
    Q_PROPERTY(double duration READ duration NOTIFY timingChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    Q_PROPERTY(bool shortenPauses READ shortenPauses WRITE setShortenPauses NOTIFY timingChanged)

public:
    explicit CastPlayer(QObject *parent = nullptr);
    ~CastPlayer() override;

    Terminal *terminal() const { return m_term; }
    QObject *terminalObject() const;
    QString path() const { return m_path; }
    QString title() const { return m_title; }
    bool loaded() const { return m_loaded; }
    QString error() const { return m_error; }
    double duration() const;
    double position() const;
    bool playing() const { return m_playing; }
    double speed() const { return m_speed; }
    void setSpeed(double speed);
    bool shortenPauses() const { return m_shorten; }
    void setShortenPauses(bool on);

    // False, with error() saying why, if the file isn't a recording.
    Q_INVOKABLE bool load(const QString &path);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void toggle() { m_playing ? pause() : play(); }
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void step(double seconds) { seek(position() + seconds); }

    // The longest a pause lasts when pauses are shortened.
    static constexpr double kPauseLimit = 2.0;

signals:
    void loadedChanged();
    void timingChanged();
    void positionChanged();
    void playingChanged();
    void speedChanged();
    void finished();

private:
    struct Event {
        double time = 0;     // seconds from the start, as recorded
        char kind = 'o';     // 'o' output, 'r' resize ("COLSxROWS")
        QByteArray data;
    };
    bool parse(const QByteArray &file, QString *error);
    void retime();
    void reset();
    void feedUntil(double t);
    void tick();
    double eventTime(int i) const { return m_shorten ? m_short[i] : m_events[i].time; }

    Terminal *m_term = nullptr;
    QString m_path, m_title, m_error;
    bool m_loaded = false;
    int m_cols = 80, m_rows = 24;
    double m_idleLimit = 0;          // from the recording, 0 = none given
    QVector<Event> m_events;
    QVector<double> m_short;         // event times with long pauses shortened
    double m_end = 0, m_shortEnd = 0;
    int m_next = 0;                  // first event not yet on the screen

    bool m_playing = false;
    bool m_shorten = true;
    double m_speed = 1.0;
    double m_base = 0;               // position when the clock started
    double m_pausedAt = 0;
    QElapsedTimer m_clock;
    QTimer m_timer;
};

// Opens recordings in a player window: from Finder (double-click), from
// the command line, and from the message after a recording is saved.
class Recordings : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    static bool isRecording(const QString &path) { return path.endsWith(QLatin1String(".cast"), Qt::CaseInsensitive); }
    Q_INVOKABLE void open(const QString &path) { emit openRequested(path); }
signals:
    void openRequested(const QString &path);
};
