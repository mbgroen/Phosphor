#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QTimer>
#include <QUrl>
#include <QVector>

class ConnectionStore;
class Credentials;
class HistoryStore;
class Session;
class PreviewCache;
class Preferences;

// Open sessions, shown in the sidebar under "Live" with a small live preview.
class SessionManager : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles { SessionIdRole = Qt::UserRole + 1, ConnectionIdRole, NameRole, StatusRole, ProtoRole, SessionRole, HostRole };

    SessionManager(ConnectionStore *connections, Credentials *credentials, HistoryStore *history,
                   PreviewCache *previews, Preferences *prefs, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_sessions.size(); }

    // Opens (or focuses) a session for a saved connection; returns its id.
    Q_INVOKABLE QString open(const QString &connectionId);
    // Opens a one-off session from the quick-connect bar (saved as a connection).
    Q_INVOKABLE QString openQuick(const QVariantMap &connection);
    // Opens a virtual machine console file (.vv) as a one-off SPICE session.
    // Returns the session id, or "" with the reason in lastError.
    Q_INVOKABLE QString openConsoleFile(const QUrl &file);
    Q_INVOKABLE QString lastError() const { return m_lastError; }
    // A file opened from outside the app (Finder, Explorer, the command line).
    void openExternalFile(const QString &path);
    Q_INVOKABLE void close(const QString &sessionId);
    // Ends every session cleanly (on quit), so history records them as completed.
    void closeAll();
    Q_INVOKABLE Session *session(const QString &sessionId) const;
    Q_INVOKABLE QString sessionForConnection(const QString &connectionId) const;
    Q_INVOKABLE bool isOpen(const QString &connectionId) const;
    // The Files panel of a VNC session: an SSH connection to the same computer,
    // files only. Uses a saved SSH connection to that host when there is one,
    // else the VNC user name and password (on a Mac, the same account).
    Q_INVOKABLE Session *openFiles(const QString &sessionId);

signals:
    void countChanged();
    void openSessionsChanged();
    // Opened from outside the app: show it (or the error, if sessionId is "").
    void externalSessionOpened(const QString &sessionId, const QString &error);

private:
    // "Connect through" an SSH connection: give the session its tunnel.
    void attachTunnel(Session *s);
    int indexOf(const QString &sessionId) const;
    void onFinished(Session *s);
    void snapshot(Session *s);
    void snapshotAll();
    void keepPreview(Session *s);
    QString start(Session *s, const QString &server);
    QString m_lastError;

    ConnectionStore *m_connections;
    Credentials *m_credentials;
    HistoryStore *m_history;
    QVector<Session *> m_sessions;
    QHash<Session *, QString> m_historyIds;
    PreviewCache *m_previews;
    Preferences *m_prefs;
    QTimer m_snapshotTimer;
};
