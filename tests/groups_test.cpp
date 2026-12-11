// Groups in the connection list: making, renaming, moving into and
// deleting them (ConnectionStore). Uses its own test store, so your own
// list is never touched.
//
//   cmake --build build --target phosphor-groups-test && build/phosphor-groups-test

#include "core/ConnectionStore.h"

#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

static int countOf(const ConnectionStore &store, const QString &group)
{
    for (const QVariant &g : store.groups())
        if (g.toMap().value("name").toString() == group) return g.toMap().value("count").toInt();
    return -1; // not listed
}

static QString add(ConnectionStore &store, const QString &name, const QString &group)
{
    QVariantMap c = store.newConnection("ssh");
    c["name"] = name;
    c["host"] = name.toLower() + ".example";
    c["group"] = group;
    return store.save(c);
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("PhosphorGroupsTest"));
    QStandardPaths::setTestModeEnabled(true);
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir(dataDir).removeRecursively();

    {
        ConnectionStore store;
        const QString a = add(store, "Alpha", "Lab");
        const QString b = add(store, "Bravo", "Lab");
        const QString c = add(store, "Charlie", "");
        check(countOf(store, "Lab") == 2, "a group is listed with its connections");

        // A new group is empty, listed, and gets a free name.
        const QString g1 = store.addGroup();
        const QString g2 = store.addGroup();
        check(g1 == "New group" && g2 == "New group 2", "new groups get unique names");
        check(countOf(store, g1) == 0, "a new group is listed while empty");

        // Rename an empty group.
        check(store.renameGroup(g1, "Office"), "renaming an empty group works");
        check(countOf(store, g1) == -1 && countOf(store, "Office") == 0, "the empty group has its new name");
        check(!store.renameGroup("Office", "   "), "an empty name is refused");

        // Move a connection in by drag and drop.
        int edits = 0;
        QObject::connect(&store, &ConnectionStore::edited, [&] { ++edits; });
        store.moveToGroup(c, "Office");
        check(store.get(c).value("group").toString() == "Office", "moving puts the connection in the group");
        check(countOf(store, "Office") == 1, "the group counts it");
        check(edits == 1, "moving counts as an edit (so it syncs)");

        // Rename a group with connections: all of them follow.
        const QString before = store.get(a).value("modified").toString();
        check(store.renameGroup("Lab", "Workshop"), "renaming a group works");
        check(store.get(a).value("group").toString() == "Workshop"
                  && store.get(b).value("group").toString() == "Workshop", "every connection in it follows");
        check(countOf(store, "Lab") == -1 && countOf(store, "Workshop") == 2, "the old name is gone");
        check(store.get(a).value("modified").toString() >= before, "the change is stamped for sync");

        // Renaming onto an existing group joins them.
        store.renameGroup("Workshop", "Office");
        check(countOf(store, "Office") == 3, "renaming to an existing name joins the groups");

        // Moving the last one out keeps the group.
        store.moveToGroup(a, "Solo");
        store.moveToGroup(a, "");
        check(store.get(a).value("group").toString().isEmpty(), "moving to \"\" takes it out of its group");
        check(countOf(store, "Solo") == 0, "a group emptied here stays listed");

        // Editing a connection's group in the editor keeps the old group too.
        QVariantMap cb = store.get(b);
        cb["group"] = "Elsewhere";
        store.save(cb);
        check(countOf(store, "Office") == 1 && countOf(store, "Elsewhere") == 1, "editing moves it between groups");

        // Deleting a group keeps its connections.
        store.removeGroup("Office");
        check(countOf(store, "Office") == -1, "a deleted group is gone");
        check(store.count() == 3, "its connections are kept");
        check(store.get(c).value("group").toString().isEmpty(), "they no longer have a group");
        store.removeGroup("Solo");
        check(countOf(store, "Solo") == -1, "an empty group can be deleted");
        store.addGroup();
    }
    {
        // Empty groups survive a restart; used ones aren't stored twice.
        ConnectionStore store;
        check(countOf(store, "New group") == 0, "an empty group is still there after a restart");
        check(countOf(store, "Elsewhere") == 1, "groups with connections come back as before");
        int listed = 0;
        for (const QVariant &g : store.groups()) listed += g.toMap().value("name").toString() == "Elsewhere";
        check(listed == 1, "a group is listed once");
    }

    QDir(dataDir).removeRecursively();
    printf("%s\n", failures ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
    return failures ? 1 : 0;
}
