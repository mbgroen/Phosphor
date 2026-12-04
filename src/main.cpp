#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

#include "core/Preferences.h"
#include "core/ConnectionFilter.h"
#include "core/ConnectionStore.h"
#include "core/Credentials.h"
#include "core/HistoryStore.h"
#include "core/NetworkBrowser.h"
#include "core/OpenSsl.h"
#include "core/SshKeys.h"
#include "core/PreviewCache.h"
#include "core/QuickConnect.h"
#include "core/Reachability.h"
#include "sessions/RemoteView.h"
#include "terminal/TerminalView.h"
#include "sessions/SessionManager.h"

int main(int argc, char *argv[])
{
    // On macOS, keep Ctrl as Ctrl and Cmd as Meta so they reach the remote
    // machine as the keys the user actually pressed.
    QCoreApplication::setAttribute(Qt::AA_MacDontSwapCtrlAndMeta);

    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Phosphor"));
    app.setOrganizationDomain(QStringLiteral("phosphor.app"));
    app.setApplicationName(QStringLiteral("Phosphor"));
    app.setApplicationVersion(QStringLiteral(PHOSPHOR_VERSION));
    loadOpenSslProviders();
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
    filter.setSourceModel(&connections);

    qmlRegisterUncreatableType<Session>("Phosphor.Core", 1, 0, "Session", QStringLiteral("Created by SessionManager"));
    qmlRegisterType<RemoteView>("Phosphor.Core", 1, 0, "RemoteView");
    qmlRegisterType<TerminalView>("Phosphor.Core", 1, 0, "TerminalView");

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
    ctx->setContextProperty(QStringLiteral("AppVersion"), QStringLiteral(PHOSPHOR_VERSION));

    QObject::connect(&app, &QCoreApplication::aboutToQuit, &sessions, &SessionManager::closeAll);

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
#ifdef Q_OS_WIN
    // windeployqt puts Qt's QML modules in a qml folder next to Phosphor.exe,
    // but MSYS2's Qt only looks for them in its own install (share/qt6/qml).
    engine.addImportPath(QCoreApplication::applicationDirPath() + QStringLiteral("/qml"));
#endif
    engine.loadFromModule("Phosphor", "Main");

    return app.exec();
}
