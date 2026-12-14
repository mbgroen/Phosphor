#include "SessionManager.h"

#include "core/ConnectionStore.h"
#include "core/Credentials.h"
#include "core/HistoryStore.h"
#include "core/Preferences.h"
#include "core/PreviewCache.h"
#include "core/VvFile.h"

#include <QFile>
#include "sessions/RdpSession.h"
#include "sessions/SerialSession.h"
#include "sessions/SshSession.h"
#include "sessions/SpiceSession.h"
#include "sessions/VncSession.h"

SessionManager::SessionManager(ConnectionStore *connections, Credentials *credentials, HistoryStore *history,
                               PreviewCache *previews, Preferences *prefs, QObject *parent)
    : QAbstractListModel(parent)
    , m_connections(connections)
    , m_credentials(credentials)
    , m_history(history)
    , m_previews(previews)
    , m_prefs(prefs)
{
    m_snapshotTimer.setInterval(3000);
    connect(&m_snapshotTimer, &QTimer::timeout, this, &SessionManager::snapshotAll);
    m_snapshotTimer.start();
}

void SessionManager::snapshot(Session *s)
{
    if (s->statusValue() != Session::Status::Connected) return;
    QImage copy = s->snapshotImage();
    if (copy.isNull()) return;
    if (copy.width() > PreviewCache::kWidth)
        copy = copy.scaledToWidth(PreviewCache::kWidth, Qt::SmoothTransformation);
    m_previews->put(s->connectionId(), copy);
    m_connections->previewUpdated(s->connectionId());
}

void SessionManager::snapshotAll()
{
    for (Session *s : std::as_const(m_sessions))
        snapshot(s);
}

void SessionManager::keepPreview(Session *s)
{
    snapshot(s);
    if (s->connection().value("transient").toBool()) return; // a one-off console has no card to show it on
    if (m_prefs->savePreviews() && m_previews->has(s->connectionId()))
        m_previews->save(s->connectionId(), m_connections->previewPath(s->connectionId()));
}

int SessionManager::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_sessions.size();
}

QVariant SessionManager::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_sessions.size()) return {};
    Session *s = m_sessions.at(index.row());
    switch (role) {
    case SessionIdRole: return s->sessionId();
    case ConnectionIdRole: return s->connectionId();
    case NameRole: return s->name();
    case StatusRole: return s->status();
    case ProtoRole: return s->proto();
    case SessionRole: return QVariant::fromValue(s);
    case HostRole: return s->host();
    }
    return {};
}

QHash<int, QByteArray> SessionManager::roleNames() const
{
    return {{SessionIdRole, "sessionId"}, {ConnectionIdRole, "connectionId"}, {NameRole, "name"},
            {StatusRole, "status"}, {ProtoRole, "proto"}, {SessionRole, "session"}, {HostRole, "host"}};
}

QString SessionManager::open(const QString &connectionId)
{
    const QString existing = sessionForConnection(connectionId);
    if (!existing.isEmpty()) {
        Session *s = session(existing);
        if (s && (s->statusValue() == Session::Status::Failed || s->statusValue() == Session::Status::Closed)) {
            m_historyIds.insert(s, m_history->begin(s->connectionId(), s->name(), s->host(), s->proto()));
            s->reconnect();
        }
        return existing;
    }

    const QVariantMap c = m_connections->get(connectionId);
    if (c.isEmpty()) return {};

    Session *s = nullptr;
    const QString proto = c.value("proto").toString();
    // Only open the credential store when a password was saved: reading it
    // can make the macOS Keychain ask, which is pointless for a connection
    // without one (a quick connect, say).
    const QString saved = m_credentials->hasSavedPassword(connectionId) ? m_credentials->password(connectionId) : QString();
    if (proto == QLatin1String("vnc"))
        s = new VncSession(c, saved, this);
    else if (proto == QLatin1String("rdp"))
        s = new RdpSession(c, saved, this);
    else if (proto == QLatin1String("ssh"))
        s = new SshSession(c, saved, this);
    else if (proto == QLatin1String("spice"))
        s = new SpiceClientSession(c, saved, this);
    else if (proto == QLatin1String("serial"))
        s = new SerialSession(c, this);
    else
        s = new UnsupportedSession(c, this);
    attachTunnel(s);

    const int port = c.value("port").toInt();
    const QString server = port > 0 ? QStringLiteral("%1:%2").arg(c.value("host").toString()).arg(port)
                                    : c.value("host").toString();
    return start(s, server);
}

QString SessionManager::start(Session *s, const QString &server)
{
    const bool transient = s->connection().value("transient").toBool();
    connect(s, &Session::statusChanged, this, [this, s] {
        const int i = m_sessions.indexOf(s);
        if (i >= 0) emit dataChanged(index(i), index(i), {StatusRole});
        if (s->statusValue() == Session::Status::Connected && !s->connection().value("transient").toBool())
            m_connections->markConnected(s->connectionId(), s->detectedSystem());
    });
    connect(s, &Session::finished, this, [this, s] { onFinished(s); });
    connect(s, &Session::passwordToRemember, this, [this](const QString &id, const QString &user, const QString &pw) {
        m_credentials->setPassword(id, pw);
        QVariantMap c = m_connections->get(id);
        if (!user.isEmpty() && c.value("username").toString().isEmpty()) {
            c["username"] = user;
            m_connections->save(c);
        }
    });

    beginInsertRows({}, m_sessions.size(), m_sessions.size());
    m_sessions.append(s);
    endInsertRows();
    emit countChanged();
    emit openSessionsChanged();

    m_historyIds.insert(s, m_history->begin(transient ? QString() : s->connectionId(), s->name(), server, s->proto()));
    s->start();
    return s->sessionId();
}

QString SessionManager::openQuick(const QVariantMap &connection)
{
    QString id = m_connections->findMatching(connection);
    if (id.isEmpty()) id = m_connections->save(connection);
    return open(id);
}

QString SessionManager::openConsoleFile(const QUrl &file)
{
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    const VvFile::Result vv = VvFile::read(path);
    m_lastError = vv.error;
    if (!vv.error.isEmpty()) return {};
    auto *s = new SpiceClientSession(vv.connection, vv.password, this);
    const int port = vv.connection.value("port").toInt();
    return start(s, QStringLiteral("%1:%2").arg(vv.connection.value("host").toString()).arg(port));
}

void SessionManager::openExternalFile(const QString &path)
{
    const QString sid = openConsoleFile(QUrl::fromLocalFile(path));
    emit externalSessionOpened(sid, m_lastError);
}

void SessionManager::onFinished(Session *s)
{
    keepPreview(s);
    const QString historyId = m_historyIds.take(s);
    if (historyId.isEmpty()) return;
    QString outcome = s->outcome();
    if (outcome.isEmpty()) outcome = QStringLiteral("completed");
    m_history->finish(historyId, outcome, s->message());
}

void SessionManager::close(const QString &sessionId)
{
    const int i = indexOf(sessionId);
    if (i < 0) return;
    Session *s = m_sessions.at(i);
    keepPreview(s); // while the picture is still live
    s->stop();
    onFinished(s);
    beginRemoveRows({}, i, i);
    m_sessions.removeAt(i);
    endRemoveRows();
    emit countChanged();
    emit openSessionsChanged();
    s->deleteLater();
}

Session *SessionManager::session(const QString &sessionId) const
{
    const int i = indexOf(sessionId);
    return i >= 0 ? m_sessions.at(i) : nullptr;
}

QString SessionManager::sessionForConnection(const QString &connectionId) const
{
    for (Session *s : m_sessions)
        if (s->connectionId() == connectionId) return s->sessionId();
    return {};
}

bool SessionManager::isOpen(const QString &connectionId) const
{
    return !sessionForConnection(connectionId).isEmpty();
}

int SessionManager::indexOf(const QString &sessionId) const
{
    for (int i = 0; i < m_sessions.size(); ++i)
        if (m_sessions.at(i)->sessionId() == sessionId) return i;
    return -1;
}

void SessionManager::closeAll()
{
    while (!m_sessions.isEmpty())
        close(m_sessions.first()->sessionId());
}

void SessionManager::attachTunnel(Session *s)
{
    const QVariantMap c = s->connection();
    const QString viaId = c.value("via").toString();
    if (viaId.isEmpty() || c.value("proto").toString() == QLatin1String("serial")) return;
    QVariantMap via = m_connections->get(viaId);
    if (via.isEmpty() || via.value("proto").toString() != QLatin1String("ssh") || viaId == s->connectionId()) {
        s->setStartError(tr("This connection goes through an SSH connection that no longer exists. "
                            "Choose another one under Advanced, or none."));
        return;
    }
    // What the jump host forwards to, as it sees the computer: names that
    // only resolve on its side work too.
    const QString proto = c.value("proto").toString();
    const QString host = c.value("host").toString();
    const int port = c.value("port").toInt();
    QVariantList forward;
    if (proto == QLatin1String("rdp")) {
        forward << QVariantMap{{"host", QString()}, {"port", 0}}; // SOCKS: FreeRDP names the computer
    } else if (proto == QLatin1String("spice")) {
        const QVariantMap spice = c.value("spice").toMap();
        const QString address = spice.value("address").toString().isEmpty() ? host : spice.value("address").toString();
        forward << QVariantMap{{"host", address}, {"port", port > 0 ? port : 5900}};
        if (spice.value("tlsPort").toInt() > 0) forward << QVariantMap{{"host", address}, {"port", spice.value("tlsPort")}};
    } else {
        forward << QVariantMap{{"host", host}, {"port", port > 0 ? port : (proto == QLatin1String("ssh") ? 22 : 5900)}};
    }
    via["forward"] = forward;
    via.remove("via"); // one hop
    const QString password = m_credentials->hasSavedPassword(viaId) ? m_credentials->password(viaId) : QString();
    auto *t = new SshSession(via, password, s);
    connect(t, &Session::passwordToRemember, this, [this](const QString &id, const QString &, const QString &pw) {
        m_credentials->setPassword(id, pw);
    });
    s->setTunnel(t);
}

Session *SessionManager::openFiles(const QString &sessionId)
{
    Session *s = session(sessionId);
    if (!s) return nullptr;
    if (Session *f = s->filesSession()) {
        if (f->statusValue() == Session::Status::Failed || f->statusValue() == Session::Status::Closed) f->reconnect();
        return f;
    }
    // Files beside a remote screen: SSH to the same computer, through a saved
    // SSH connection to it when there is one.
    const QVariantMap remote = s->connection();
    QVariantMap c;
    QString password;
    // Through a jump host the name is the jump host's to resolve, so don't
    // look it up among saved connections: go the same way as the session.
    const bool viaJump = !remote.value("via").toString().isEmpty();
    QString sshId;
    if (!viaJump) {
        sshId = m_connections->findMatching({{"proto", "ssh"}, {"host", remote.value("host")}});
        if (sshId.isEmpty()) sshId = m_connections->findForHost(QStringLiteral("ssh"), remote.value("host").toString());
    }
    if (!sshId.isEmpty()) {
        c = m_connections->get(sshId);
        if (m_credentials->hasSavedPassword(sshId)) password = m_credentials->password(sshId);
    } else {
        const QString id = s->connectionId() + QStringLiteral(":ssh");
        c = {{"id", id}, {"name", s->name()}, {"proto", "ssh"}, {"host", remote.value("host")},
             {"username", remote.value("username")}, {"transient", true}};
        if (viaJump) c["via"] = remote.value("via");
        if (m_credentials->hasSavedPassword(id)) password = m_credentials->password(id);
        else if (!remote.value("username").toString().isEmpty() && m_credentials->hasSavedPassword(s->connectionId()))
            password = m_credentials->password(s->connectionId()); // a Mac: the same account
    }
    c["filesOnly"] = true;
    auto *f = new SshSession(c, password, s);
    connect(f, &Session::passwordToRemember, this, [this](const QString &id, const QString &, const QString &pw) {
        m_credentials->setPassword(id, pw);
    });
    attachTunnel(f); // before QML sees it: tunnelSession is constant
    s->setFilesSession(f);
    f->start();
    return f;
}
