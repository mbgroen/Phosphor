#include <QFileOpenEvent>
#include <QGuiApplication>
#include <QFontDatabase>
#include <QDir>
#include <QFont>
#include <QIcon>
#include <QTimer>
#include <QUrl>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

#ifndef Q_OS_WIN
#include <csignal>
#endif

#include "core/SerialPorts.h"
#include "core/Preferences.h"
#include "core/ConnectionFilter.h"
#include "core/ConnectionStore.h"
#include "core/ConnectionTransfer.h"
#include "core/ConnectionSync.h"
#include "core/Credentials.h"
#include "core/HistoryStore.h"
#include "core/NetworkBrowser.h"
#include "core/OpenSsl.h"
#include "core/SshKeys.h"
#include "core/Updater.h"
#include "core/PreviewCache.h"
#include "core/QuickConnect.h"
#include "core/Reachability.h"
#include "sessions/RemoteView.h"
#include "terminal/TerminalView.h"
#include "sessions/SessionManager.h"
#include "sessions/SessionRecorder.h"
#include "sessions/CastPlayer.h"

namespace {

// Console files (.vv), connection files (.phr) and terminal recordings
// (.cast) opened from Finder:
// macOS hands them over as events, also at launch. Windows and Linux pass
// them on the command line.
class FileOpener : public QObject
{
public:
    FileOpener(SessionManager *sessions, ConnectionTransfer *transfer, Recordings *recordings)
        : m_sessions(sessions), m_transfer(transfer), m_recordings(recordings) {}
    // Until the window exists there's nothing to show a session in.
    void setReady()
    {
        m_ready = true;
        const QStringList pending = std::exchange(m_pending, {});
        for (const QString &path : pending) open(path);
    }
    void open(const QString &path)
    {
        const bool console = path.endsWith(QLatin1String(".vv"), Qt::CaseInsensitive);
        const bool recording = Recordings::isRecording(path);
        if (!console && !recording && !path.endsWith(QLatin1String(".phr"), Qt::CaseInsensitive)) return;
        if (!m_ready) m_pending << path;
        else if (recording) m_recordings->open(path);
        else if (console) m_sessions->openExternalFile(path);
        else m_transfer->openExternal(path);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::FileOpen) {
            open(static_cast<QFileOpenEvent *>(event)->file());
            return true;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    SessionManager *m_sessions;
    ConnectionTransfer *m_transfer;
    Recordings *m_recordings;
    QStringList m_pending;
    bool m_ready = false;
};

} // namespace

int main(int argc, char *argv[])
{
#ifndef Q_OS_WIN
    // A server that hangs up while a protocol library is writing to it must
    // end that session, not Phosphor (see preventSigPipe()).
    std::signal(SIGPIPE, SIG_IGN);
#endif

    // On macOS, keep Ctrl as Ctrl and Cmd as Meta so they reach the remote
    // machine as the keys the user actually pressed.
    QCoreApplication::setAttribute(Qt::AA_MacDontSwapCtrlAndMeta);

#ifndef PHOSPHOR_DISTRO_PACKAGE
    // SPICE brings its own GStreamer libraries; never let them load another
    // installation's plugins (Homebrew's, the Linux distribution's), which may
    // be built for a different version. Phosphor doesn't use any yet.
    if (!qEnvironmentVariableIsSet("GST_PLUGIN_SYSTEM_PATH_1_0")) qputenv("GST_PLUGIN_SYSTEM_PATH_1_0", "");
    if (!qEnvironmentVariableIsSet("GST_PLUGIN_PATH_1_0")) qputenv("GST_PLUGIN_PATH_1_0", "");
    qputenv("GST_REGISTRY_FORK", "no");
#endif

    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Phosphor"));
    app.setOrganizationDomain(QStringLiteral("phosphor.app"));
    app.setApplicationName(QStringLiteral("Phosphor"));
    app.setApplicationVersion(QStringLiteral(PHOSPHOR_VERSION));
    loadOpenSslProviders();
#ifdef PHOSPHOR_DISTRO_PACKAGE
    // Wayland takes the window's icon and name from the menu entry.
    app.setDesktopFileName(QStringLiteral("phosphor"));
#endif
    app.setWindowIcon(QIcon(QStringLiteral(":/qt/qml/Phosphor/icons/app.svg")));

    // Same controls on every platform: the look is defined by our QML, not the OS.
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    Preferences prefs;
    ConnectionStore connections;
    HistoryStore history;
    Credentials credentials;
    QuickConnect quickConnect;
    auto *previews = new PreviewCache; // owned by the engine below
    connections.setPreviewCache(previews);
    SessionManager sessions(&connections, &credentials, &history, previews, &prefs);
    Reachability reachability(&connections);
    ConnectionFilter filter;
    NetworkBrowser nearby;
    SshKeys sshKeys;
    SerialPorts serialPorts;
    filter.setSourceModel(&connections);
    filter.setOnlineOnly(prefs.onlineOnly());
    QObject::connect(&prefs, &Preferences::onlineOnlyChanged, &filter,
                     [&] { filter.setOnlineOnly(prefs.onlineOnly()); });
    ConnectionTransfer transfer(&connections, &credentials);
    ConnectionSync sync(&connections);
    Updater updater;
    Recordings recordings;
    FileOpener opener(&sessions, &transfer, &recordings);
    app.installEventFilter(&opener);
    for (const QString &arg : QCoreApplication::arguments().mid(1)) // Linux desktops may pass file:// URLs
        opener.open(arg.startsWith(QLatin1String("file:")) ? QUrl(arg).toLocalFile() : arg);

    qmlRegisterUncreatableType<Session>("Phosphor.Core", 1, 0, "Session", QStringLiteral("Created by SessionManager"));
    qmlRegisterType<RemoteView>("Phosphor.Core", 1, 0, "RemoteView");
    qmlRegisterType<TerminalView>("Phosphor.Core", 1, 0, "TerminalView");
    qmlRegisterType<SessionRecorder>("Phosphor.Core", 1, 0, "SessionRecorder");
    qmlRegisterType<CastPlayer>("Phosphor.Core", 1, 0, "CastPlayer");

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("preview"), previews);
    QQmlContext *ctx = engine.rootContext();
    ctx->setContextProperty(QStringLiteral("Store"), &connections);
    ctx->setContextProperty(QStringLiteral("ConnectionList"), &filter);
    ctx->setContextProperty(QStringLiteral("History"), &history);
    ctx->setContextProperty(QStringLiteral("Credentials"), &credentials);
    ctx->setContextProperty(QStringLiteral("QuickConnect"), &quickConnect);
    ctx->setContextProperty(QStringLiteral("SshKeys"), &sshKeys);
    ctx->setContextProperty(QStringLiteral("Sessions"), &sessions);
    ctx->setContextProperty(QStringLiteral("Prefs"), &prefs);
    ctx->setContextProperty(QStringLiteral("Reachability"), &reachability);
    ctx->setContextProperty(QStringLiteral("Nearby"), &nearby);
    ctx->setContextProperty(QStringLiteral("SerialPorts"), &serialPorts);
    ctx->setContextProperty(QStringLiteral("Transfer"), &transfer);
    ctx->setContextProperty(QStringLiteral("Sync"), &sync);
    ctx->setContextProperty(QStringLiteral("Updates"), &updater);
    ctx->setContextProperty(QStringLiteral("Recordings"), &recordings);
    ctx->setContextProperty(QStringLiteral("AppVersion"), QStringLiteral(PHOSPHOR_VERSION));

    // Phosphor's own fonts (fonts/ in the source), so text looks and fits the
    // same on macOS, Windows and Linux. A file whose name has "Mono" in it is
    // the monospaced one. Without them, PTheme falls back to the system's.
    // The operating system's own interface font, before ours replaces it:
    // PTheme's fallback when Phosphor's fonts are missing.
    ctx->setContextProperty(QStringLiteral("SystemFont"), QFontDatabase::systemFont(QFontDatabase::GeneralFont).family());
    QString appFont, appMonoFont;
    const QDir fontDir(QStringLiteral(":/fonts"));
    for (const QString &f : fontDir.entryList({QStringLiteral("*.ttf"), QStringLiteral("*.otf")}, QDir::Files, QDir::Name)) {
        const int id = QFontDatabase::addApplicationFont(fontDir.filePath(f));
        const QStringList families = id >= 0 ? QFontDatabase::applicationFontFamilies(id) : QStringList();
        if (families.isEmpty()) continue;
        QString &slot = f.contains(QStringLiteral("Mono"), Qt::CaseInsensitive) ? appMonoFont : appFont;
        if (slot.isEmpty()) slot = families.first();
    }
    if (!appFont.isEmpty()) {
        QFont f(appFont);
        f.setPointSizeF(app.font().pointSizeF());
        app.setFont(f);
    }
    ctx->setContextProperty(QStringLiteral("AppFont"), appFont);
    ctx->setContextProperty(QStringLiteral("AppMonoFont"), appMonoFont);

    QObject::connect(&app, &QCoreApplication::aboutToQuit, &sessions, &SessionManager::closeAll);

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
#ifdef Q_OS_WIN
    // windeployqt puts Qt's QML modules in a qml folder next to Phosphor.exe,
    // but MSYS2's Qt only looks for them in its own install (share/qt6/qml).
    engine.addImportPath(QCoreApplication::applicationDirPath() + QStringLiteral("/qml"));
#endif
    engine.loadFromModule("Phosphor", "Main");
    QTimer::singleShot(0, &app, [&opener] { opener.setReady(); });

    return app.exec();
}
