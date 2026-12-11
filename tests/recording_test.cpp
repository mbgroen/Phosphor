// Session recording, end to end, with stand-in sessions: no server needed.
//
//   phosphor-recording-test <folder>
//
// 1. A graphical session (a square moving across a 640x400 picture, which
//    changes to 800x600 halfway) is recorded for 3 seconds. Checks: a video
//    file appears, it plays (QMediaPlayer), it lasts about 3 seconds and
//    has the first picture's size.
// 2. A terminal session is recorded while text (with a character split
//    between two packets) and a resize arrive. Checks the asciicast v2 file:
//    header with the size, the screen at the start, the text joined up,
//    the resize, rising times.
// Prints PASS/FAIL lines; exit status 0 when all pass.

#include "sessions/Session.h"
#include "sessions/SessionRecorder.h"
#include "terminal/Terminal.h"

#include <QAudioOutput>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaPlayer>
#include <QPainter>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVideoSink>
#include <cstdio>

namespace {

int failures = 0;
void check(bool ok, const QString &what)
{
    printf("%s: %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}

void wait(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

// Draws a moving square; switches to another size halfway, as a window
// resize would.
class PictureSession : public Session
{
public:
    PictureSession() : Session(QVariantMap{{"id", "p"}, {"name", "Picture: test/1"}, {"proto", "vnc"}}, nullptr)
    {
        connect(&m_timer, &QTimer::timeout, this, [this] { draw(); });
    }
    void start() override
    {
        setStatus(Status::Connected);
        draw();
        m_timer.start(40);
    }
    void stop() override { m_timer.stop(); setStatus(Status::Closed); }
    void bigger() { m_size = QSize(800, 600); }

private:
    void draw()
    {
        {
            QMutexLocker lock(&m_frameMutex);
            if (m_frame.size() != m_size) m_frame = QImage(m_size, QImage::Format_RGB32);
            m_frame.fill(QColor(20, 30, 40));
            QPainter p(&m_frame);
            p.fillRect(QRect((m_step * 8) % (m_size.width() - 60), 100, 60, 60), QColor(40, 220, 160));
            ++m_step;
        }
        if (m_frameSize != m_size) {
            m_frameSize = m_size;
            emit frameSizeChanged();
        }
        emit frameUpdated(QRect(QPoint(), m_size));
    }
    QTimer m_timer;
    QSize m_size{640, 400};
    int m_step = 0;
};

class TextSession : public Session
{
public:
    TextSession() : Session(QVariantMap{{"id", "t"}, {"name", "Text"}, {"proto", "ssh"}}, nullptr)
    {
        m_term.resize(24, 80);
    }
    void start() override { setStatus(Status::Connected); }
    void stop() override { setStatus(Status::Closed); }
    Terminal *terminal() const override { return const_cast<Terminal *>(&m_term); }
    Terminal m_term;
};

void settle(int ms) { wait(ms); } // ::wait is POSIX wait() on macOS

// Collects what the recorder reports when it finishes.
struct Outcome {
    QString path, error;
    bool done = false;
    explicit Outcome(SessionRecorder &rec)
    {
        QObject::connect(&rec, &SessionRecorder::finished, [this](const QString &p, const QString &e) {
            path = p;
            error = e;
            done = true;
        });
    }
    QString wait()
    {
        for (int i = 0; i < 200 && !done; ++i) settle(50);
        return path;
    }
};

} // namespace

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (argc > 1) qputenv("HOME", argv[1]); // the Movies/Videos folder under it
    QStandardPaths::setTestModeEnabled(false);

    // ---- 1. video (not on macOS yet: SessionRecorder::videoAvailable)
    if (!SessionRecorder::videoAvailable()) {
        printf("SKIP: video recording isn't available in this build\n");
    } else {
        PictureSession session;
        session.start();
        wait(200);
        SessionRecorder rec;
        rec.setSession(&session);
        Outcome outcome(rec);
        rec.start();
        check(rec.recording(), QStringLiteral("video recording starts (%1)").arg(outcome.error));
        wait(1500);
        session.bigger();
        wait(1500);
        check(rec.seconds() >= 2, QStringLiteral("the time shown counts up (%1 s)").arg(rec.seconds()));
        rec.stop();
        const QString path = outcome.wait();
        check(!path.isEmpty() && QFile::exists(path),
              QStringLiteral("video saved: %1 %2").arg(QFileInfo(path).fileName(), outcome.error));
        check(path.startsWith(SessionRecorder::folder()), QStringLiteral("in %1").arg(SessionRecorder::folder()));
        check(QFileInfo(path).fileName().startsWith(QLatin1String("Picture- test-1 ")),
              QStringLiteral("name made safe for a file: %1").arg(QFileInfo(path).fileName()));
        check(rec.lastFile() == path, QStringLiteral("lastFile is the new file"));

        QMediaPlayer player;
        QVideoSink sink;
        player.setVideoSink(&sink);
        QSize seen;
        QObject::connect(&sink, &QVideoSink::videoFrameChanged, [&](const QVideoFrame &f) { if (seen.isEmpty()) seen = f.size(); });
        player.setSource(QUrl::fromLocalFile(path));
        for (int i = 0; i < 100 && player.mediaStatus() != QMediaPlayer::LoadedMedia
                        && player.mediaStatus() != QMediaPlayer::InvalidMedia; ++i)
            wait(50);
        check(player.mediaStatus() == QMediaPlayer::LoadedMedia, QStringLiteral("the video opens"));
        const qint64 ms = player.duration();
        check(ms > 2400 && ms < 3800, QStringLiteral("it lasts about 3 seconds (%1 ms)").arg(ms));
        player.play();
        for (int i = 0; i < 60 && seen.isEmpty(); ++i) wait(50);
        check(seen == QSize(640, 400), QStringLiteral("its picture is 640x400 (%1x%2)").arg(seen.width()).arg(seen.height()));
        player.stop();
    }

    // ---- 2. terminal
    {
        TextSession session;
        session.start();
        session.m_term.feed("before recording $ ");
        SessionRecorder rec;
        rec.setSession(&session);
        Outcome outcome(rec);
        rec.start();
        check(rec.recording(), QStringLiteral("terminal recording starts"));
        wait(100);
        session.m_term.feed("echo h\xc3");   // "é" split over two packets
        wait(100);
        session.m_term.feed("\xa9llo\r\n");
        session.m_term.resize(30, 100);
        wait(100);
        rec.stop();
        const QString path = outcome.wait();
        check(path.endsWith(QLatin1String(".cast")), QStringLiteral("cast saved: %1 %2").arg(QFileInfo(path).fileName(), outcome.error));
        QFile f(path);
        f.open(QIODevice::ReadOnly);
        const QList<QByteArray> lines = f.readAll().split('\n');
        const QJsonObject header = QJsonDocument::fromJson(lines.value(0)).object();
        check(header.value("version").toInt() == 2 && header.value("width").toInt() == 80 && header.value("height").toInt() == 24,
              QStringLiteral("header: version 2, 80x24"));
        QString output, resize;
        double last = -1;
        bool rising = true;
        for (int i = 1; i < lines.size(); ++i) {
            if (lines[i].isEmpty()) continue;
            const QJsonArray e = QJsonDocument::fromJson(lines[i]).array();
            if (e.at(0).toDouble() < last) rising = false;
            last = e.at(0).toDouble();
            if (e.at(1).toString() == QLatin1String("o")) output += e.at(2).toString();
            if (e.at(1).toString() == QLatin1String("r")) resize = e.at(2).toString();
        }
        check(output.contains(QLatin1String("before recording $")), QStringLiteral("starts with what was on the screen"));
        check(output.contains(QStringLiteral("echo héllo")), QStringLiteral("text joined up, the split character whole"));
        check(resize == QLatin1String("100x30"), QStringLiteral("resize recorded (%1)").arg(resize));
        check(rising, QStringLiteral("times only go up"));
    }

    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
