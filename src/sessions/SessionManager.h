#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QVector>

class ConnectionStore;
class Credentials;
class HistoryStore;
class Session;

// Open sessions, shown in the sidebar under "Open sessions".
class SessionManager : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles { SessionIdRole = Qt::UserRole + 1, ConnectionIdRole, NameRole, StatusRole, ProtoRole, SessionRole };

    SessionManager(ConnectionStore *connections, Credentials *credentials, HistoryStore *history, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_sessions.size(); }

    // Opens (or focuses) a session for a saved connection; returns its id.
    Q_INVOKABLE QString open(const QString &connectionId);
    // Opens a one-off session from the quick-connect bar (saved as a connection).
    Q_INVOKABLE QString openQuick(const QVariantMap &connection);
    Q_INVOKABLE void close(const QString &sessionId);
    // Ends every session cleanly (on quit), so history records them as completed.
    void closeAll();
    Q_INVOKABLE Session *session(const QString &sessionId) const;
    Q_INVOKABLE QString sessionForConnection(const QString &connectionId) const;
    Q_INVOKABLE bool isOpen(const QString &connectionId) const;

signals:
    void countChanged();
    void openSessionsChanged();

private:
    int indexOf(const QString &sessionId) const;
    void onFinished(Session *s);

    ConnectionStore *m_connections;
    Credentials *m_credentials;
    HistoryStore *m_history;
    QVector<Session *> m_sessions;
    QHash<Session *, QString> m_historyIds;
};
