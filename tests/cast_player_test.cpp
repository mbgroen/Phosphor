// Playing terminal recordings (CastPlayer): asciicast version 2 (what
// Phosphor and asciinema 2 write) and 3 (asciinema 3), jumping back and
// forth, shortened pauses, a change of size, playing in real time, and
// files that aren't recordings.
//
//   cmake --build build --target phosphor-cast-player-test && build/phosphor-cast-player-test

#include "sessions/CastPlayer.h"
#include "terminal/Terminal.h"

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

static void settle(int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

static QString write(const QTemporaryDir &dir, const char *name, const QByteArray &text)
{
    const QString path = dir.filePath(QString::fromLatin1(name));
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(text);
    return path;
}

static QString row(const CastPlayer &p, int r)
{
    return p.terminal()->screenRowText(r).trimmed();
}

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;

    // Version 2: times from the start. A 60-second pause before "three".
    const QString v2 = write(dir, "v2.cast",
        "{\"version\": 2, \"width\": 40, \"height\": 10, \"timestamp\": 1700000000, \"title\": \"demo\"}\n"
        "[0.5, \"o\", \"one\\r\\n\"]\n"
        "[1.0, \"i\", \"typed\"]\n"
        "[1.5, \"o\", \"two\\r\\n\"]\n"
        "[61.5, \"o\", \"three\\r\\n\"]\n"
        "[62.0, \"r\", \"60x12\"]\n"
        "[62.5, \"o\", \"\\u00e9t\\u00e9 \\u2713\\r\\n\"]\n");

    CastPlayer p;
    check(p.load(v2), "a version 2 recording loads");
    check(p.title() == QLatin1String("demo"), "its title is read");
    check(p.terminal()->cols() == 40 && p.terminal()->rows() == 10, "the screen has the recorded size");
    check(qAbs(p.duration() - (62.5 - 58.0)) < 1e-6, "with pauses shortened, the 60-second pause lasts 2 seconds");
    p.setShortenPauses(false);
    check(qAbs(p.duration() - 62.5) < 1e-6, "without, the recording lasts as long as it did");

    p.seek(1.6);
    check(row(p, 0) == QLatin1String("one") && row(p, 1) == QLatin1String("two") && row(p, 2).isEmpty(),
          "jumping to 1.6 s shows the first two lines");
    check(!p.terminal()->screenRowText(0).contains(QLatin1String("typed")), "typed input isn't shown");
    p.seek(62.5);
    check(row(p, 2) == QLatin1String("three"), "jumping ahead shows the rest");
    check(p.terminal()->cols() == 60 && p.terminal()->rows() == 12, "a change of size in the recording is followed");
    check(row(p, 3) == QString::fromUtf8("été ✓"), "non-ASCII text comes out right");
    p.seek(0.7);
    check(row(p, 0) == QLatin1String("one") && row(p, 1).isEmpty(), "jumping back shows the screen as it was then");
    check(p.terminal()->cols() == 40, "and at the size it was then");

    // Switching shortened pauses keeps the same moment of the recording.
    p.seek(61.6);
    p.setShortenPauses(true);
    check(qAbs(p.position() - 3.5) < 1e-6, "turning shortened pauses on stays at the same moment");
    check(row(p, 2) == QLatin1String("three"), "and the screen stays the same");

    // Playing in real time, at 8×: the 4.5 seconds take about 0.6 s.
    p.seek(0);
    p.setSpeed(8);
    bool finished = false;
    QObject::connect(&p, &CastPlayer::finished, [&] { finished = true; });
    QElapsedTimer t;
    t.start();
    p.play();
    check(p.playing(), "it plays");
    while (!finished && t.elapsed() < 5000) settle(20);
    check(finished && t.elapsed() > 400 && t.elapsed() < 2000, "at 8× it's done in well under a second");
    check(!p.playing() && qAbs(p.position() - p.duration()) < 1e-6, "and stops at the end");
    check(row(p, 3) == QString::fromUtf8("été ✓"), "showing the whole recording");
    p.play();
    check(p.playing() && p.position() < 0.5, "playing again starts from the beginning");
    p.pause();
    const double at = p.position();
    settle(200);
    check(!p.playing() && p.position() == at, "pausing stops the clock");

    // Version 3: times since the event before, size under "term", an
    // idle limit of its own.
    const QString v3 = write(dir, "v3.cast",
        "{\"version\": 3, \"term\": {\"cols\": 50, \"rows\": 8}, \"idle_time_limit\": 1}\n"
        "# a comment\n"
        "[0.2, \"o\", \"a\\r\\n\"]\n"
        "[0.3, \"m\", \"marker\"]\n"
        "[10, \"o\", \"b\\r\\n\"]\n"
        "[0.5, \"x\", \"0\"]\n");
    check(p.load(v3), "a version 3 recording loads");
    check(p.terminal()->cols() == 50 && p.terminal()->rows() == 8, "with its size");
    check(qAbs(p.duration() - (0.2 + 1.0)) < 1e-6, "its own idle limit shortens the pauses");
    p.setShortenPauses(false);
    check(qAbs(p.duration() - 10.5) < 1e-6, "relative times add up");
    p.seek(p.duration());
    check(row(p, 0) == QLatin1String("a") && row(p, 1) == QLatin1String("b"), "and it shows the output");
    check(p.title() == QLatin1String("v3"), "with no title, the file's name is the title");

    // Not recordings.
    check(!p.load(write(dir, "notes.cast", "hello\n")) && !p.error().isEmpty(), "a text file is refused with a reason");
    check(!p.loaded() && p.duration() == 0, "and nothing is loaded");
    check(!p.load(write(dir, "v1.cast", "{\"version\": 1, \"stdout\": []}")), "asciicast version 1 is refused");
    check(!p.load(dir.filePath(QStringLiteral("missing.cast"))) && !p.error().isEmpty(), "a missing file is refused");
    p.play();
    check(!p.playing(), "and there's nothing to play");

    // A recording that's only a header plays as an empty screen.
    check(p.load(write(dir, "empty.cast", "{\"version\": 2, \"width\": 80, \"height\": 24}\n")) && p.duration() == 0,
          "an empty recording loads, 0 seconds long");

    check(Recordings::isRecording(QStringLiteral("/x/Session.CAST")) && !Recordings::isRecording(QStringLiteral("a.phr")),
          ".cast files are recognised");

    printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
