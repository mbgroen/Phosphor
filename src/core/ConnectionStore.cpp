#include "ConnectionStore.h"
#include "PreviewCache.h"
#include "RdpFile.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#include <algorithm>

namespace {

QVariantMap defaultVnc()
{
    return {
        {"quality", "automatic"},      // automatic | high | medium | low
        {"colorDepth", 24},            // 24 | 16 | 8
        {"scaling", "fit"},            // fit | resize (the remote desktop follows the window) | actual
        {"viewOnly", false},
        {"shareSession", true},
        {"clipboard", true},
        {"localCursor", true},
        {"passShortcuts", true},
        {"auth", "automatic"},         // automatic | rsaaes | vencrypt | vncpassword | ard | mslogon | none
        {"encodings", ""},             // empty = by quality preset
        {"compressLevel", -1},         // -1 = by quality preset
    };
}

QVariantMap defaultRdp()
{
    return {
        {"resolution", "window"},      // window | fullscreen | 1920x1080 | ...
        {"retina", true},
        {"security", "negotiate"},     // negotiate | nla | tls | rdp
        {"redirection", true},         // GNOME remote login / RDS brokers
        {"gfx", true},                 // graphics pipeline, H.264
        {"clipboard", true},
        {"audio", true},
        {"microphone", false},
        {"printers", false},           // this computer's printers, in the remote session
        {"sharedFolder", ""},
        {"monitors", 1},       // 1-4 remote monitors side by side; the window shows one
        {"gateway", ""},
        {"gatewayUser", ""},
        {"ignoreCert", false},
    };
}

QVariantMap defaultSsh()
{
    return {
        {"identityFile", ""},
        {"agent", true},
        {"sshConfig", true},
        {"fontSize", 13},
        {"optionAsMeta", false},
    };
}

QVariantMap defaultSerial()
{
    return {
        {"baud", 115200},      // what a Raspberry Pi and most current equipment use
        {"dataBits", 8},
        {"parity", "none"},
        {"stopBits", 1},
        {"flow", "none"},
        {"usbId", ""},         // the USB adapter, to find its port again after it moves
        {"wake", true},        // press Return once when connected, so a prompt appears
    };
}

QVariantMap defaultSpice()
{
    return {
        {"resize", true},      // make the guest's screen match the window (needs the SPICE agent)
        {"clipboard", true},
        {"viewOnly", false},
        {"tlsPort", 0},        // 0 = no TLS port
        {"proxy", ""},         // http://host:3128, as Proxmox uses
        {"audio", true},       // play the guest's sound
        {"microphone", false},
        {"monitors", 1},       // ask the guest for this many (needs the agent)
        {"sharedFolder", ""},  // a local folder the guest opens through spice-webdavd
        {"sharedReadOnly", false},
    };
}

QVariantMap mergeDefaults(const QVariantMap &defaults, const QVariant &value)
{
    QVariantMap out = defaults;
    const QVariantMap given = value.toMap();
    for (auto it = given.cbegin(); it != given.cend(); ++it)
        out.insert(it.key(), it.value());
    return out;
}

} // namespace

ConnectionStore::ConnectionStore(QObject *parent)
    : QAbstractListModel(parent)
{
    // Adding or removing a connection can change how many are online.
    connect(this, &ConnectionStore::countsChanged, this, &ConnectionStore::onlineCountChanged);
    load();
}

int ConnectionStore::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant ConnectionStore::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size())
        return {};
    const QVariantMap &c = m_items.at(index.row());
    const QString proto = c.value("proto").toString();
    switch (role) {
    case IdRole: return c.value("id");
    case Qt::DisplayRole:
    case NameRole: return c.value("name");
    case ProtoRole: return proto;
    case HostRole: return c.value("host");
    case PortRole: return c.value("port");
    case UsernameRole: return c.value("username");
    case DomainRole: return c.value("domain");
    case GroupRole: return c.value("group");
    case OsRole: return c.value("os");
    case FavoriteRole: return c.value("favorite").toBool();
    case LastConnectedRole: return c.value("lastConnected");
    case LastConnectedTextRole: {
        const QDateTime when = QDateTime::fromString(c.value("lastConnected").toString(), Qt::ISODate);
        return when.isValid() ? relativeTime(when) : QStringLiteral("Never connected");
    }
    case ServerLabelRole: {
        const int port = c.value("port").toInt();
        const QString host = c.value("host").toString();
        return (port > 0 && port != defaultPort(proto)) ? QStringLiteral("%1:%2").arg(host).arg(port) : host;
    }
    case UserLabelRole: {
        const QString user = c.value("username").toString();
        const QString domain = c.value("domain").toString();
        if (user.isEmpty()) return QString();
        return domain.isEmpty() ? user : domain + QLatin1Char('\\') + user;
    }
    case GatewayRole: return proto == QLatin1String("rdp") ? c.value("rdp").toMap().value("gateway") : QVariant(QString());
    case DataRole: return c;
    case ReachableRole: return m_reachable.value(c.value("id").toString(), QStringLiteral("unknown"));
    case PreviewRole: {
        const QString id = c.value("id").toString();
        if (!m_previews || !m_previews->has(id)) return QString();
        // The counter changes the URL so QML reloads the picture after an update.
        return QStringLiteral("image://preview/%1?v=%2").arg(id).arg(m_previewStamp.value(id));
    }
    }
    return {};
}

QHash<int, QByteArray> ConnectionStore::roleNames() const
{
    return {
        {IdRole, "connectionId"},
        {NameRole, "name"},
        {ProtoRole, "proto"},
        {HostRole, "host"},
        {PortRole, "port"},
        {UsernameRole, "username"},
        {DomainRole, "domain"},
        {GroupRole, "group"},
        {OsRole, "os"},
        {FavoriteRole, "favorite"},
        {LastConnectedRole, "lastConnected"},
        {LastConnectedTextRole, "lastConnectedText"},
        {ServerLabelRole, "serverLabel"},
        {UserLabelRole, "userLabel"},
        {GatewayRole, "gateway"},
        {DataRole, "connectionData"},
        {ReachableRole, "reachable"},
        {PreviewRole, "preview"},
    };
}

int ConnectionStore::favoriteCount() const
{
    return int(std::count_if(m_items.cbegin(), m_items.cend(),
                             [](const QVariantMap &c) { return c.value("favorite").toBool(); }));
}

int ConnectionStore::recentCount() const
{
    return int(std::count_if(m_items.cbegin(), m_items.cend(),
                             [](const QVariantMap &c) { return !c.value("lastConnected").toString().isEmpty(); }));
}

QVariantList ConnectionStore::groups() const
{
    QMap<QString, int> counts; // sorted by name
    for (const QVariantMap &c : m_items) {
        const QString g = c.value("group").toString().trimmed();
        if (!g.isEmpty())
            counts[g] += 1;
    }
    for (const QString &g : m_emptyGroups)
        if (!counts.contains(g)) counts.insert(g, 0);
    QVariantList out;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it)
        out.append(QVariantMap{{"name", it.key()}, {"count", it.value()}});
    return out;
}

QVariantMap ConnectionStore::protoCounts() const
{
    QVariantMap out{{"all", int(m_items.size())}, {"vnc", 0}, {"rdp", 0}, {"ssh", 0}, {"spice", 0}, {"serial", 0}};
    for (const QVariantMap &c : m_items) {
        const QString p = c.value("proto").toString();
        out[p] = out.value(p).toInt() + 1;
    }
    return out;
}

void ConnectionStore::setReachable(const QString &id, const QString &state)
{
    if (m_reachable.value(id) == state) return;
    m_reachable.insert(id, state);
    const int i = indexOf(id);
    if (i >= 0) emit dataChanged(index(i), index(i), {ReachableRole});
    emit onlineCountChanged();
}

int ConnectionStore::onlineCount() const
{
    int n = 0;
    for (const QVariantMap &c : m_items)
        if (m_reachable.value(c.value("id").toString()) == QLatin1String("online"))
            ++n;
    return n;
}

QString ConnectionStore::previewPath(const QString &id) const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/previews");
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + id + QStringLiteral(".jpg");
}

void ConnectionStore::setPreviewCache(PreviewCache *cache)
{
    m_previews = cache;
    for (const QVariantMap &c : std::as_const(m_items)) {
        const QString id = c.value("id").toString();
        if (QFile::exists(previewPath(id))) cache->load(id, previewPath(id));
    }
}

void ConnectionStore::clearPreviews()
{
    for (const QVariantMap &c : std::as_const(m_items)) {
        const QString id = c.value("id").toString();
        QFile::remove(previewPath(id));
        if (m_previews) m_previews->forget(id);
        previewUpdated(id);
    }
}

void ConnectionStore::previewUpdated(const QString &id)
{
    m_previewStamp[id] += 1;
    const int i = indexOf(id);
    if (i >= 0) emit dataChanged(index(i), index(i), {PreviewRole});
}

QVariantMap ConnectionStore::get(const QString &id) const
{
    const int i = indexOf(id);
    return i >= 0 ? m_items.at(i) : QVariantMap();
}

QVariantMap ConnectionStore::newConnection(const QString &proto) const
{
    return normalized({{"proto", proto}});
}

int ConnectionStore::defaultPort(const QString &proto) const
{
    if (proto == QLatin1String("rdp")) return 3389;
    if (proto == QLatin1String("ssh")) return 22;
    if (proto == QLatin1String("serial")) return 0;
    return 5900;
}

QVariantMap ConnectionStore::normalized(QVariantMap c) const
{
    if (c.value("id").toString().isEmpty())
        c["id"] = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString proto = c.value("proto").toString();
    if (proto != "rdp" && proto != "vnc" && proto != "ssh" && proto != "spice" && proto != "serial")
        c["proto"] = "vnc";
    for (const char *key : {"name", "host", "username", "domain", "group", "notes"})
        if (!c.contains(key)) c[key] = QString();
    if (!c.contains("os")) c["os"] = "unknown";
    if (!c.contains("port")) c["port"] = 0;           // 0 = protocol default
    if (!c.contains("favorite")) c["favorite"] = false;
    if (c.value("name").toString().trimmed().isEmpty())
        c["name"] = c.value("host");
    c["vnc"] = mergeDefaults(defaultVnc(), c.value("vnc"));
    {
        // Before 0.1.10 "Use all monitors" was a switch that did nothing;
        // it's dropped, so a connection keeps working as it did (one monitor).
        QVariantMap rdp = c.value("rdp").toMap();
        rdp.remove("multiMonitor");
        c["rdp"] = mergeDefaults(defaultRdp(), rdp);
    }
    c["ssh"] = mergeDefaults(defaultSsh(), c.value("ssh"));
    c["spice"] = mergeDefaults(defaultSpice(), c.value("spice"));
    if (proto == QLatin1String("serial")) c["serial"] = mergeDefaults(defaultSerial(), c.value("serial"));
    c.remove("password"); // passwords never go to disk, only the keychain
    return c;
}

namespace {
// What a connection is, apart from when it was used or changed.
QVariantMap content(QVariantMap c)
{
    c.remove("lastConnected");
    c.remove("modified");
    return c;
}
} // namespace

QString ConnectionStore::nowStamp()
{
    return QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
}

QString ConnectionStore::save(const QVariantMap &connection)
{
    QVariantMap c = normalized(connection);
    const QString id = c.value("id").toString();
    const int i = indexOf(id);
    bool changed = true;
    if (i >= 0) {
        c["lastConnected"] = c.contains("lastConnected") ? c["lastConnected"] : m_items[i].value("lastConnected");
        changed = content(c) != content(m_items[i]);
        keepGroup(m_items[i].value("group").toString());
        c["modified"] = changed ? nowStamp() : m_items[i].value("modified");
        m_items[i] = c;
        emit dataChanged(index(i), index(i));
    } else {
        c["modified"] = nowStamp();
        m_deleted.remove(id);
        beginInsertRows({}, m_items.size(), m_items.size());
        m_items.append(c);
        endInsertRows();
    }
    persist();
    emit countsChanged();
    if (changed) emit edited();
    return id;
}

QString ConnectionStore::findMatching(const QVariantMap &want) const
{
    const QString proto = want.value("proto").toString();
    const QString host = want.value("host").toString();
    const int port = want.value("port").toInt() > 0 ? want.value("port").toInt() : defaultPort(proto);
    const QString user = want.value("username").toString();
    for (const QVariantMap &c : m_items) {
        const int cport = c.value("port").toInt() > 0 ? c.value("port").toInt() : defaultPort(proto);
        if (c.value("proto").toString() == proto && c.value("host").toString().compare(host, Qt::CaseInsensitive) == 0
            && cport == port && (user.isEmpty() || c.value("username").toString() == user))
            return c.value("id").toString();
    }
    return {};
}

QString ConnectionStore::findForHost(const QString &proto, const QString &host) const
{
    for (const QVariantMap &c : m_items)
        if (c.value("proto").toString() == proto && c.value("host").toString().compare(host, Qt::CaseInsensitive) == 0)
            return c.value("id").toString();
    return {};
}

QVariantList ConnectionStore::listOf(const QString &proto) const
{
    QList<QVariantMap> found;
    for (const QVariantMap &c : m_items)
        if (c.value("proto").toString() == proto) found.append(c);
    std::sort(found.begin(), found.end(), [](const QVariantMap &a, const QVariantMap &b) {
        return a.value("name").toString().localeAwareCompare(b.value("name").toString()) < 0;
    });
    QVariantList out;
    for (const QVariantMap &c : found)
        out.append(QVariantMap{{"id", c.value("id")}, {"name", c.value("name")}, {"host", c.value("host")}});
    return out;
}

QVariantList ConnectionStore::summary() const
{
    QList<QVariantMap> all(m_items.cbegin(), m_items.cend());
    std::sort(all.begin(), all.end(), [](const QVariantMap &a, const QVariantMap &b) {
        const QString ga = a.value("group").toString().trimmed(), gb = b.value("group").toString().trimmed();
        if (ga.isEmpty() != gb.isEmpty()) return gb.isEmpty();
        if (const int c = ga.localeAwareCompare(gb)) return c < 0;
        return a.value("name").toString().localeAwareCompare(b.value("name").toString()) < 0;
    });
    QVariantList out;
    for (const QVariantMap &c : all)
        out.append(QVariantMap{{"id", c.value("id")}, {"name", c.value("name")}, {"proto", c.value("proto")},
                               {"host", c.value("host")}, {"group", c.value("group").toString().trimmed()},
                               {"via", c.value("via")}});
    return out;
}

QString ConnectionStore::duplicate(const QString &id)
{
    QVariantMap c = get(id);
    if (c.isEmpty()) return {};
    c.remove("id");
    c.remove("lastConnected");
    c["name"] = c.value("name").toString() + QStringLiteral(" copy");
    return save(c);
}

void ConnectionStore::remove(const QString &id)
{
    const int i = indexOf(id);
    if (i < 0) return;
    beginRemoveRows({}, i, i);
    m_items.removeAt(i);
    endRemoveRows();
    QFile::remove(previewPath(id));
    if (m_previews) m_previews->forget(id);
    m_reachable.remove(id);
    m_deleted.insert(id, nowStamp());
    persist();
    emit countsChanged();
    emit edited();
}

bool ConnectionStore::hasGroup(const QString &name) const
{
    const QString n = name.trimmed();
    if (n.isEmpty()) return false;
    if (m_emptyGroups.contains(n)) return true;
    for (const QVariantMap &c : m_items)
        if (c.value("group").toString().trimmed() == n) return true;
    return false;
}

void ConnectionStore::keepGroup(const QString &name)
{
    const QString n = name.trimmed();
    if (!n.isEmpty() && !m_emptyGroups.contains(n)) m_emptyGroups.append(n);
}

void ConnectionStore::setGroupOf(int i, const QString &group)
{
    m_items[i]["group"] = group;
    m_items[i]["modified"] = nowStamp();
    emit dataChanged(index(i), index(i));
}

QString ConnectionStore::addGroup()
{
    const QString base = QStringLiteral("New group");
    QString name = base;
    for (int n = 2; hasGroup(name); ++n) name = base + QLatin1Char(' ') + QString::number(n);
    keepGroup(name);
    persist();
    emit countsChanged();
    return name;
}

bool ConnectionStore::renameGroup(const QString &from, const QString &to)
{
    const QString old = from.trimmed(), name = to.trimmed();
    if (old.isEmpty() || name.isEmpty()) return false;
    if (old == name) return true;
    bool touched = false;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].value("group").toString().trimmed() != old) continue;
        setGroupOf(i, name);
        touched = true;
    }
    const bool wasKept = m_emptyGroups.removeAll(old) > 0;
    if (wasKept && !touched) keepGroup(name);
    persist();
    emit countsChanged();
    if (touched) emit edited();
    return true;
}

void ConnectionStore::moveToGroup(const QString &id, const QString &group)
{
    const int i = indexOf(id);
    const QString name = group.trimmed();
    if (i < 0) return;
    const QString old = m_items[i].value("group").toString().trimmed();
    if (old == name) return;
    setGroupOf(i, name);
    // The group it leaves stays in the sidebar, even when it's now empty.
    keepGroup(old);
    persist();
    emit countsChanged();
    emit edited();
}

void ConnectionStore::removeGroup(const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty()) return;
    bool touched = false;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].value("group").toString().trimmed() != n) continue;
        setGroupOf(i, QString());
        touched = true;
    }
    m_emptyGroups.removeAll(n);
    persist();
    emit countsChanged();
    if (touched) emit edited();
}

void ConnectionStore::toggleFavorite(const QString &id)
{
    const int i = indexOf(id);
    if (i < 0) return;
    m_items[i]["favorite"] = !m_items[i].value("favorite").toBool();
    m_items[i]["modified"] = nowStamp();
    emit dataChanged(index(i), index(i));
    persist();
    emit countsChanged();
    emit edited();
}

void ConnectionStore::clearRecent()
{
    bool changed = false;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].remove("lastConnected") == 0) continue;
        changed = true;
        emit dataChanged(index(i), index(i));
    }
    if (!changed) return;
    persist();
    emit countsChanged();
}

void ConnectionStore::markConnected(const QString &id, const QString &detectedSystem)
{
    const int i = indexOf(id);
    if (i < 0) return;
    m_items[i]["lastConnected"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    // Fill in the kind of computer when the user left it open; their own
    // choice always wins.
    const QString os = m_items[i].value("os").toString();
    if (!detectedSystem.isEmpty() && (os.isEmpty() || os == QLatin1String("unknown")))
        m_items[i]["os"] = detectedSystem;
    emit dataChanged(index(i), index(i));
    persist();
    emit countsChanged();
}

int ConnectionStore::importRdpFile(const QUrl &file)
{
    QVariantMap c = RdpFile::read(file.toLocalFile());
    if (c.isEmpty()) return 0;
    save(c);
    return 1;
}

bool ConnectionStore::exportRdpFile(const QString &id, const QUrl &file) const
{
    const QVariantMap c = get(id);
    return !c.isEmpty() && RdpFile::write(c, file.toLocalFile());
}

QString ConnectionStore::relativeTime(const QDateTime &when)
{
    const qint64 secs = when.secsTo(QDateTime::currentDateTime());
    if (secs < 60) return QStringLiteral("Just now");
    if (secs < 3600) { const auto m = secs / 60; return QStringLiteral("%1 minute%2 ago").arg(m).arg(m == 1 ? "" : "s"); }
    if (secs < 86400) { const auto h = secs / 3600; return QStringLiteral("%1 hour%2 ago").arg(h).arg(h == 1 ? "" : "s"); }
    const auto d = secs / 86400;
    if (d == 1) return QStringLiteral("Yesterday");
    if (d < 7) return QStringLiteral("%1 days ago").arg(d);
    if (d < 14) return QStringLiteral("Last week");
    if (d < 60) return QStringLiteral("%1 weeks ago").arg(d / 7);
    return when.date().toString(QStringLiteral("MMM d, yyyy"));
}

int ConnectionStore::indexOf(const QString &id) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items.at(i).value("id").toString() == id)
            return i;
    return -1;
}

QString ConnectionStore::filePath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/connections.json");
}

void ConnectionStore::load()
{
    QFile f(filePath());
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonArray arr = root.value("connections").toArray();
    for (const QJsonValue &v : arr)
        m_items.append(normalized(v.toObject().toVariantMap()));
    for (const QJsonValue &v : root.value("groups").toArray())
        keepGroup(v.toString());
    // Deletions are only needed until every computer has seen them.
    const QString cutoff = QDateTime::currentDateTimeUtc().addDays(-180).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
    const QJsonObject deleted = root.value("deleted").toObject();
    for (auto it = deleted.begin(); it != deleted.end(); ++it)
        if (it.value().toString() >= cutoff) m_deleted.insert(it.key(), it.value().toString());
}

void ConnectionStore::persist() const
{
    // A kept group that has connections again is just a group.
    m_emptyGroups.removeIf([this](const QString &g) {
        return std::any_of(m_items.cbegin(), m_items.cend(),
                           [&](const QVariantMap &c) { return c.value("group").toString().trimmed() == g; });
    });
    QJsonArray arr;
    for (const QVariantMap &c : m_items)
        arr.append(QJsonObject::fromVariantMap(c));
    QSaveFile f(filePath());
    if (!f.open(QIODevice::WriteOnly)) return;
    QJsonObject deleted;
    for (auto it = m_deleted.cbegin(); it != m_deleted.cend(); ++it) deleted.insert(it.key(), it.value());
    QJsonObject root{{"version", 1}, {"connections", arr}};
    if (!deleted.isEmpty()) root.insert("deleted", deleted);
    if (!m_emptyGroups.isEmpty()) root.insert("groups", QJsonArray::fromStringList(m_emptyGroups));
    f.write(QJsonDocument(root).toJson());
    f.commit();
}

QVariantMap ConnectionStore::syncSnapshot() const
{
    QVariantList list;
    for (QVariantMap c : m_items) {
        c.remove("lastConnected"); // when you used it here is yours alone
        list.append(c);
    }
    QVariantMap deleted;
    for (auto it = m_deleted.cbegin(); it != m_deleted.cend(); ++it) deleted.insert(it.key(), it.value());
    return {{"connections", list}, {"deleted", deleted}};
}

bool ConnectionStore::applySync(const QVariantList &connections, const QVariantMap &deleted)
{
    bool changed = false;
    // Their deletions: remember them, and remove ours unless we changed it since.
    for (auto it = deleted.cbegin(); it != deleted.cend(); ++it) {
        const QString when = it.value().toString();
        if (when > m_deleted.value(it.key())) m_deleted.insert(it.key(), when);
        const int i = indexOf(it.key());
        if (i >= 0 && m_items[i].value("modified").toString() < when) {
            beginRemoveRows({}, i, i);
            m_items.removeAt(i);
            endRemoveRows();
            QFile::remove(previewPath(it.key()));
            if (m_previews) m_previews->forget(it.key());
            m_reachable.remove(it.key());
            changed = true;
        }
    }
    // Their connections: new ones, and newer versions of ours.
    QSet<QString> theirIds;
    for (const QVariant &v : connections) theirIds.insert(v.toMap().value("id").toString());
    for (const QVariant &v : connections) {
        QVariantMap c = v.toMap();
        const QString id = c.value("id").toString();
        const QString modified = c.value("modified").toString();
        if (id.isEmpty()) continue;
        if (m_deleted.contains(id) && m_deleted.value(id) >= modified) continue; // removed here later
        c.remove("lastConnected");
        c = normalized(c);
        c["modified"] = modified;
        const int i = indexOf(id);
        if (i < 0) {
            // Set up on both computers before syncing: keep one, don't add a twin.
            const QString twin = findMatching(c);
            if (!twin.isEmpty() && !theirIds.contains(twin)) continue;
            beginInsertRows({}, m_items.size(), m_items.size());
            m_items.append(c);
            endInsertRows();
            changed = true;
        } else if (modified > m_items[i].value("modified").toString()) {
            if (m_items[i].contains("lastConnected")) c["lastConnected"] = m_items[i].value("lastConnected");
            m_items[i] = c;
            emit dataChanged(index(i), index(i));
            changed = true;
        }
    }
    if (changed) {
        persist();
        emit countsChanged();
    }
    return changed;
}
