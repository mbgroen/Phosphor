#include "CastPlayer.h"

#include "terminal/Terminal.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

CastPlayer::CastPlayer(QObject *parent)
    : QObject(parent)
    , m_term(new Terminal(this))
{
    m_timer.setInterval(33); // about 30 pictures a second
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &CastPlayer::tick);
}

CastPlayer::~CastPlayer() = default;

QObject *CastPlayer::terminalObject() const
{
    return m_term;
}

double CastPlayer::duration() const
{
    return m_shorten ? m_shortEnd : m_end;
}

double CastPlayer::position() const
{
    if (!m_playing) return m_pausedAt;
    return std::min(duration(), m_base + m_clock.nsecsElapsed() / 1e9 * m_speed);
}

void CastPlayer::setSpeed(double speed)
{
    speed = std::clamp(speed, 0.25, 16.0);
    if (qFuzzyCompare(speed, m_speed)) return;
    if (m_playing) { // carry on from here at the new speed
        m_base = position();
        m_clock.restart();
    }
    m_speed = speed;
    emit speedChanged();
}

void CastPlayer::setShortenPauses(bool on)
{
    if (on == m_shorten) return;
    // Stay at the same moment of the recording: the last event shown.
    const int shown = m_next - 1;
    m_shorten = on;
    const double at = shown >= 0 ? eventTime(shown) : 0;
    if (m_playing) {
        m_base = at;
        m_clock.restart();
    } else {
        m_pausedAt = at;
    }
    emit timingChanged();
    emit positionChanged();
}

bool CastPlayer::load(const QString &path)
{
    pause();
    m_path = path;
    m_loaded = false;
    m_error.clear();
    m_events.clear();
    m_short.clear();
    m_end = m_shortEnd = 0;
    m_pausedAt = 0;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        m_error = tr("Couldn't open %1.").arg(QFileInfo(path).fileName());
    } else if (parse(f.readAll(), &m_error)) {
        m_loaded = true;
        retime();
    }
    if (m_title.isEmpty()) m_title = QFileInfo(path).completeBaseName();
    reset();
    emit loadedChanged();
    emit timingChanged();
    emit positionChanged();
    return m_loaded;
}

bool CastPlayer::parse(const QByteArray &file, QString *error)
{
    const QList<QByteArray> lines = file.split('\n');
    int i = 0;
    while (i < lines.size() && lines[i].trimmed().isEmpty()) ++i;
    const QJsonObject header = i < lines.size() ? QJsonDocument::fromJson(lines[i]).object() : QJsonObject();
    const int version = header.value(QLatin1String("version")).toInt();
    if (version != 2 && version != 3) {
        *error = tr("This isn't a terminal recording that Phosphor can play (asciicast version 2 or 3).");
        return false;
    }
    if (version == 2) {
        m_cols = header.value(QLatin1String("width")).toInt(80);
        m_rows = header.value(QLatin1String("height")).toInt(24);
    } else {
        const QJsonObject term = header.value(QLatin1String("term")).toObject();
        m_cols = term.value(QLatin1String("cols")).toInt(80);
        m_rows = term.value(QLatin1String("rows")).toInt(24);
    }
    m_cols = std::clamp(m_cols, 10, 1000);
    m_rows = std::clamp(m_rows, 2, 500);
    m_title = header.value(QLatin1String("title")).toString();
    m_idleLimit = header.value(QLatin1String("idle_time_limit")).toDouble(0);

    // Version 2 gives each event's time from the start, version 3 the time
    // since the event before. Lines that aren't events are skipped.
    double t = 0;
    for (++i; i < lines.size(); ++i) {
        const QByteArray line = lines[i].trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        const QJsonArray e = QJsonDocument::fromJson(line).array();
        if (e.size() < 3) continue;
        const double time = e.at(0).toDouble();
        t = version == 2 ? std::max(t, time) : t + std::max(0.0, time);
        const QString kind = e.at(1).toString();
        if (kind != QLatin1String("o") && kind != QLatin1String("r")) continue; // input, markers, exit
        m_events.append({t, kind.at(0).toLatin1(), e.at(2).toString().toUtf8()});
    }
    m_end = m_events.isEmpty() ? 0 : m_events.last().time;
    return true;
}

void CastPlayer::retime()
{
    // Pauses no longer than the recording's own limit, or ours.
    const double limit = m_idleLimit > 0 ? m_idleLimit : kPauseLimit;
    m_short.resize(m_events.size());
    double previous = 0, t = 0;
    for (int i = 0; i < m_events.size(); ++i) {
        t += std::min(m_events[i].time - previous, limit);
        previous = m_events[i].time;
        m_short[i] = t;
    }
    m_shortEnd = m_short.isEmpty() ? 0 : m_short.last();
}

void CastPlayer::reset()
{
    // A full reset (RIS), an empty scrollback and the recording's size.
    m_term->feed(QByteArrayLiteral("\x1b" "c"));
    m_term->clearScrollback();
    m_term->clearSelection();
    m_term->resize(m_rows, m_cols);
    m_next = 0;
}

void CastPlayer::feedUntil(double t)
{
    QByteArray output; // fed in one go: much faster when jumping ahead
    while (m_next < m_events.size() && eventTime(m_next) <= t) {
        const Event &e = m_events[m_next++];
        if (e.kind == 'o') {
            output += e.data;
            continue;
        }
        const QList<QByteArray> size = e.data.split('x');
        const int cols = size.value(0).toInt(), rows = size.value(1).toInt();
        if (cols > 0 && rows > 0) {
            if (!output.isEmpty()) m_term->feed(std::exchange(output, {}));
            m_term->resize(std::clamp(rows, 2, 500), std::clamp(cols, 10, 1000));
        }
    }
    if (!output.isEmpty()) m_term->feed(output);
}

void CastPlayer::play()
{
    if (!m_loaded || m_playing) return;
    if (m_pausedAt >= duration()) seek(0); // from the start again
    m_base = m_pausedAt;
    m_clock.start();
    m_playing = true;
    m_timer.start();
    emit playingChanged();
}

void CastPlayer::pause()
{
    if (!m_playing) return;
    m_pausedAt = position();
    m_playing = false;
    m_timer.stop();
    emit playingChanged();
    emit positionChanged();
}

void CastPlayer::seek(double seconds)
{
    if (!m_loaded) return;
    const double t = std::clamp(seconds, 0.0, duration());
    // Going back means building the screen up again from the start.
    if (m_next > 0 && eventTime(m_next - 1) > t) reset();
    feedUntil(t);
    if (m_playing) {
        m_base = t;
        m_clock.restart();
    } else {
        m_pausedAt = t;
    }
    emit positionChanged();
}

void CastPlayer::tick()
{
    const double t = position();
    feedUntil(t);
    emit positionChanged();
    if (t >= duration()) {
        pause();
        m_pausedAt = duration();
        emit finished();
    }
}
