#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QHash>
#include <QVariantMap>
#include <QVector>

// Holds every saved connection. Each connection is a QVariantMap so QML can
// edit it as a plain JavaScript object; protocol options live in nested maps
// ("vnc", "rdp", "ssh"). Data is stored as JSON in the app data folder on
// this computer only.
class PreviewCache;

class ConnectionStore : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countsChanged)
    Q_PROPERTY(int favoriteCount READ favoriteCount NOTIFY countsChanged)
    Q_PROPERTY(int recentCount READ recentCount NOTIFY countsChanged)
    Q_PROPERTY(QVariantList groups READ groups NOTIFY countsChanged)
    Q_PROPERTY(QVariantMap protoCounts READ protoCounts NOTIFY countsChanged)
    Q_PROPERTY(int onlineCount READ onlineCount NOTIFY onlineCountChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        ProtoRole,
        HostRole,
        PortRole,
        UsernameRole,
        DomainRole,
        GroupRole,
        OsRole,
        FavoriteRole,
        LastConnectedRole,
        LastConnectedTextRole,
        ServerLabelRole,
        UserLabelRole,
        GatewayRole,
        DataRole,
        ReachableRole,   // "online" | "offline" | "unknown" (not saved)
        PreviewRole,     // file URL of the last screen picture, or ""
    };

    explicit ConnectionStore(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    int favoriteCount() const;
    int recentCount() const;
    QVariantList groups() const;
    QVariantMap protoCounts() const;
    int onlineCount() const; // saved connections whose computer answers right now

    // Live reachability from the background prober (kept in memory only).
    void setReachable(const QString &id, const QString &state);
    // Where the screen picture for a connection lives, and a hook to tell
    // views it changed.
    QString previewPath(const QString &id) const;
    void previewUpdated(const QString &id);
    void setPreviewCache(PreviewCache *cache);
    // Deletes every saved screen picture (when the user turns previews off).
    Q_INVOKABLE void clearPreviews();

    Q_INVOKABLE QVariantMap get(const QString &id) const;
    Q_INVOKABLE QVariantMap newConnection(const QString &proto = QStringLiteral("vnc")) const;
    // Inserts or updates; returns the id.
    Q_INVOKABLE QString save(const QVariantMap &connection);
    Q_INVOKABLE QString duplicate(const QString &id);
    // A saved connection to the same place (protocol, server, port and user,
    // when given), so typing a known address doesn't create a copy.
    Q_INVOKABLE QString findMatching(const QVariantMap &connection) const;
    // Any saved connection of this kind to this host, whatever its port or user.
    QString findForHost(const QString &proto, const QString &host) const;
    // The saved connections of one kind, as {id, name, host}, sorted by name.
    Q_INVOKABLE QVariantList listOf(const QString &proto) const;
    // Every connection as {id, name, proto, host, group, via}, by group
    // (connections without one last) and then by name.
    Q_INVOKABLE QVariantList summary() const;
    Q_INVOKABLE void remove(const QString &id);

    // ---- Groups ----
    // A group is the "group" field of its connections. A group you made, or
    // emptied here, stays listed (count 0) until you delete it.
    // A new, empty group called "New group" (or "New group 2", ...).
    Q_INVOKABLE QString addGroup();
    // Renames a group in every connection that's in it. When the new name is
    // already a group, the two become one. Returns false for an empty name.
    Q_INVOKABLE bool renameGroup(const QString &from, const QString &to);
    // Puts one connection in a group ("" = no group).
    Q_INVOKABLE void moveToGroup(const QString &id, const QString &group);
    // Removes the group; its connections stay, without a group.
    Q_INVOKABLE void removeGroup(const QString &name);
    Q_INVOKABLE bool hasGroup(const QString &name) const;
    Q_INVOKABLE void toggleFavorite(const QString &id);
    // Empties "Recently used"; the session log keeps its own history.
    Q_INVOKABLE void clearRecent();
    Q_INVOKABLE void markConnected(const QString &id, const QString &detectedSystem = {});
    Q_INVOKABLE int defaultPort(const QString &proto) const;

    Q_INVOKABLE int importRdpFile(const QUrl &file);
    Q_INVOKABLE bool exportRdpFile(const QString &id, const QUrl &file) const;

    static QString relativeTime(const QDateTime &when);

    // ---- Sync between computers (see ConnectionSync) ----
    // Each connection carries "modified" (UTC, set when you change it) and
    // a deleted connection leaves its id and time behind, so another
    // computer can tell which version is newer and what was removed.
    // What this computer has, without what stays local ("lastConnected"):
    // {"connections": [...], "deleted": {id: time}}.
    QVariantMap syncSnapshot() const;
    // Takes what another computer has: newer versions replace ours, newer
    // deletions remove ours. Returns true when anything here changed.
    bool applySync(const QVariantList &connections, const QVariantMap &deleted);
    static QString nowStamp(); // UTC, sortable as text

signals:
    void countsChanged();
    void onlineCountChanged();
    // You added, changed or removed a connection here (not a sync).
    void edited();

private:
    int indexOf(const QString &id) const;
    QVariantMap normalized(QVariantMap c) const;
    void load();
    void persist() const;
    QString filePath() const;

    QVector<QVariantMap> m_items;
    // Groups with no connections that are kept anyway (this computer only).
    mutable QStringList m_emptyGroups; // pruned on persist()
    void keepGroup(const QString &name);
    void setGroupOf(int i, const QString &group);
    QHash<QString, QString> m_deleted; // id -> when it was removed (for sync)
    QHash<QString, QString> m_reachable;
    QHash<QString, int> m_previewStamp;
    PreviewCache *m_previews = nullptr;
};
