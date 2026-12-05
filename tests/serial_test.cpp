// End-to-end check of a serial console, with no hardware: a pseudo-terminal
// plays the device. It answers the Return that Phosphor sends on connect
// with a login prompt, and echoes what's typed.
//
//   cmake --build build --target phosphor-serial-test && build/phosphor-serial-test
//
// Prints "PASS" once the prompt is on the terminal and a typed line came back.
// Also checks the messages for a port that isn't there. macOS and Linux only.

#include "sessions/SerialSession.h"
#include "terminal/Terminal.h"

#include <QGuiApplication>
#include <QSocketNotifier>
#include <QTimer>

#include <cstdio>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <util.h>
#else
#include <pty.h>
#endif

static QString screenText(Terminal *t)
{
    t->selectAll();
    const QString text = t->selectedText();
    t->clearSelection();
    return text;
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    int exitCode = 1;
    auto finish = [&](bool ok, const QString &why) {
        printf("%s%s%s\n", ok ? "PASS" : "FAIL", why.isEmpty() ? "" : ": ", qPrintable(why));
        exitCode = ok ? 0 : 1;
        app.quit();
    };

    // A port that isn't there fails with a message that says what to do.
    {
        SerialSession missing(QVariantMap{{"id", "m"}, {"name", "m"}, {"proto", "serial"}, {"host", "/dev/phosphor-none"}});
        missing.start();
        printf("missing port: %s — %s\n", qPrintable(missing.status()), qPrintable(missing.message()));
        if (missing.status() != QLatin1String("failed") || !missing.message().contains(QLatin1String("isn't connected"))) {
            printf("FAIL: expected \"isn't connected\"\n");
            return 1;
        }
    }

    int master = -1, slave = -1;
    char name[128] = {};
    if (openpty(&master, &slave, name, nullptr, nullptr) != 0) {
        printf("FAIL: openpty\n");
        return 1;
    }
    termios raw{};
    tcgetattr(slave, &raw);
    cfmakeraw(&raw);
    tcsetattr(slave, TCSANOW, &raw);
    fcntl(master, F_SETFL, fcntl(master, F_GETFL) | O_NONBLOCK);
    printf("device: %s\n", name);

    // The "device": a prompt for the first Return, then echo.
    bool prompted = false;
    QSocketNotifier device(master, QSocketNotifier::Read);
    QObject::connect(&device, &QSocketNotifier::activated, [&] {
        char buf[256];
        const ssize_t n = read(master, buf, sizeof buf);
        if (n <= 0) return;
        if (!prompted && memchr(buf, '\r', size_t(n))) {
            prompted = true;
            const char prompt[] = "\r\nrouter login: ";
            (void)!write(master, prompt, sizeof prompt - 1);
            return;
        }
        (void)!write(master, buf, size_t(n));
    });

    SerialSession session(QVariantMap{
        {"id", "s"}, {"name", "s"}, {"proto", "serial"}, {"host", QString::fromLocal8Bit(name)},
        {"serial", QVariantMap{{"baud", 9600}}},
    });
    bool typed = false, reading = false;
    QObject::connect(session.terminal(), &Terminal::changed, &app, [&] {
        if (reading) return; // reading the screen selects it, which is a change too
        reading = true;
        const QString screen = screenText(session.terminal());
        reading = false;
        if (!typed && screen.contains(QLatin1String("router login:"))) {
            typed = true;
            printf("prompt: ok\n");
            session.terminal()->sendText(QStringLiteral("admin"));
        } else if (typed && screen.contains(QLatin1String("router login: admin"))) {
            printf("server name: %s\n", qPrintable(session.serverName()));
            finish(session.serverName().endsWith(QLatin1String("9600 8N1")), QString());
        }
    });
    QObject::connect(&session, &Session::statusChanged, &app, [&] {
        printf("status: %s %s\n", qPrintable(session.status()), qPrintable(session.message()));
        if (session.status() == QLatin1String("failed")) finish(false, session.message());
    });
    QTimer::singleShot(10000, &app, [&] { finish(false, QStringLiteral("timed out:\n") + screenText(session.terminal())); });
    session.start();
    app.exec();
    session.stop();
    close(slave);
    close(master);
    return exitCode;
}
