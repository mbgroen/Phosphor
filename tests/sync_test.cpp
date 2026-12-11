// Keeping connections in sync through a folder (ConnectionSync and
// ConnectionStore::applySync). This computer is the real thing, with its
// own test store (your own list is never touched); "the other computer" is
// a file this test writes into the folder the way Phosphor would.
//
//   cmake --build build --target phosphor-sync-test && build/phosphor-sync-test

#include "core/ConnectionStore.h"
#include "core/ConnectionSync.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

static void wait(int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

static QString stamp(int secondsFromNow)
{
    return QDateTime::currentDateTimeUtc().addSecs(secondsFromNow).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
}

static QJsonObject conn(const QString &id, const QString &name, const QString &modified)
{
    return {{"id", id}, {"name", name}, {"proto", "ssh"}, {"host", name.toLower() + ".example"},
            {"modified", modified}};
}

// What "the other computer" has, written as its own file in the folder.
static void writeOther(const QString &dir, const QJsonArray &connections, const QJsonObject &deleted = {})
{
    QDir().mkpath(dir + "/Phosphor");
    QFile f(dir + "/Phosphor/other-computer.json");
    f.open(QIODevice::WriteOnly);
    f.write(QJsonDocument(QJsonObject{{"format", "phosphor-sync"}, {"version", 1}, {"device", "other-computer"},
                                      {"connections", connections}, {"deleted", deleted}}).toJson());
}

static QJsonObject readOwn(const ConnectionSync &sync)
{
    QFile f(sync.ownFile());
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

static QString nameOf(ConnectionStore &store, const QString &id) { return store.get(id).value("name").toString(); }

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("PhosphorTest"));
    app.setApplicationName(QStringLiteral("PhosphorSyncTest"));
    QStandardPaths::setTestModeEnabled(true);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    // A clean test store and settings every run.
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();
    QSettings().clear();

    QTemporaryDir folder;
    ConnectionStore store;
    ConnectionSync sync(&store);
    check(!sync.enabled(), "off until a folder is chosen");

    // Something here before syncing starts.
    QVariantMap mine = store.newConnection(QStringLiteral("ssh"));
    mine["name"] = "Mine";
    mine["host"] = "mine.example";
    const QString mineId = store.save(mine);
    store.markConnected(mineId);

    // The other computer already has one connection.
    writeOther(folder.path(), {conn("y", "Yours", stamp(-60))});
    sync.start(QUrl::fromLocalFile(folder.path()));
    check(sync.enabled(), "syncing once a folder is chosen");
    check(nameOf(store, "y") == "Yours", "a connection from the other computer arrives");
    check(nameOf(store, mineId) == "Mine", "what was here before stays");
    QJsonObject own = readOwn(sync);
    check(own.value("format").toString() == "phosphor-sync", "this computer writes its own file");
    bool hasMine = false, hasLastConnected = false, hasPassword = false;
    for (const QJsonValue &v : own.value("connections").toArray()) {
        if (v.toObject().value("id").toString() == mineId) hasMine = true;
        if (v.toObject().contains("lastConnected")) hasLastConnected = true;
        if (v.toObject().contains("password")) hasPassword = true;
    }
    check(hasMine && own.value("connections").toArray().size() == 2, "... with everything, merged");
    check(!hasLastConnected, "... but not when you last used them (that stays here)");
    check(!hasPassword, "... and no passwords");
    check(sync.status().contains("1 other computer"), "status counts the other computer");

    // Both computers had the same server before syncing: no second copy.
    {
        QVariantMap here = store.newConnection(QStringLiteral("ssh"));
        here["name"] = "NAS";
        here["host"] = "nas.example";
        const QString hereId = store.save(here);
        QJsonObject twin = conn("nas-there", "NAS", stamp(-10));
        twin["host"] = "nas.example";
        writeOther(folder.path(), {conn("y", "Yours", stamp(-60)), twin});
        const int before = store.count();
        sync.syncNow();
        check(store.count() == before && store.get("nas-there").isEmpty(), "the same server set up on both isn't added twice");
        store.remove(hereId);
    }

    // The other computer renames it later: the newer version wins.
    writeOther(folder.path(), {conn("y", "Yours renamed", stamp(-30))});
    sync.syncNow();
    check(nameOf(store, "y") == "Yours renamed", "a newer change from the other computer arrives");

    // An older version doesn't overwrite a newer one here.
    QVariantMap y = store.get("y");
    y["name"] = "Changed here";
    store.save(y);
    writeOther(folder.path(), {conn("y", "Yours renamed", stamp(-30))});
    sync.syncNow();
    check(nameOf(store, "y") == "Changed here", "an older version doesn't undo a newer change here");
    wait(1500); // written shortly after an edit
    bool ownHasChange = false;
    for (const QJsonValue &v : readOwn(sync).value("connections").toArray())
        if (v.toObject().value("name").toString() == "Changed here") ownHasChange = true;
    check(ownHasChange, "a change here is written for the other computers");

    // Deleted on the other computer after our last change: gone here too.
    writeOther(folder.path(), {}, QJsonObject{{mineId, stamp(5)}});
    sync.syncNow();
    check(store.get(mineId).isEmpty(), "a deletion on the other computer removes it here");

    // Deleted here: the other computer's older copy doesn't bring it back.
    QVariantMap z = store.newConnection(QStringLiteral("ssh"));
    z["name"] = "Zed";
    z["host"] = "zed.example";
    const QString zId = store.save(z);
    const QString zModified = store.get(zId).value("modified").toString();
    store.remove(zId);
    QJsonObject zOld = conn(zId, "Zed", zModified);
    writeOther(folder.path(), {zOld});
    sync.syncNow();
    check(store.get(zId).isEmpty(), "a connection deleted here isn't brought back by an older copy");
    wait(1500);
    check(readOwn(sync).value("deleted").toObject().contains(zId), "the deletion is written for the others");

    // ... but if they changed it after we deleted it, their change wins.
    writeOther(folder.path(), {conn(zId, "Zed again", stamp(10))});
    sync.syncNow();
    check(nameOf(store, zId) == "Zed again", "a change made after the deletion brings it back");

    // A file that isn't one of ours, or half written, is ignored.
    {
        QFile f(folder.path() + "/Phosphor/notes.json");
        f.open(QIODevice::WriteOnly);
        f.write("{ not json");
    }
    const int before = store.count();
    sync.syncNow();
    check(store.count() == before && !sync.problem(), "other files in the folder are ignored");

    // The folder disappears (a share that isn't connected).
    const QString path = folder.path();
    const QString moved = path + "-moved";
    QDir().rename(path, moved);
    sync.syncNow();
    check(sync.problem(), "a missing folder is reported");
    QDir().rename(moved, path);
    sync.syncNow();
    check(!sync.problem(), "... and recovers when it's back");

    // Stop: connections stay, this computer's file goes.
    const QString ownFile = sync.ownFile();
    sync.stop();
    check(!sync.enabled() && !QFile::exists(ownFile), "stop removes this computer's file");
    check(nameOf(store, zId) == "Zed again" && nameOf(store, "y") == "Changed here", "... and keeps the connections");

    // Settled once started again after a restart of the app.
    {
        ConnectionSync again(&store);
        check(!again.enabled(), "stopped stays stopped after a restart");
    }

    printf(failures ? "\n%d test(s) failed.\n" : "\nAll sync tests passed.\n", failures);
    return failures ? 1 : 0;
}
