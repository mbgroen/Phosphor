#pragma once

#include <QAbstractListModel>
#include <QStringList>
#include <QUrl>
#include <QVector>
#include <functional>

class SftpWorker;
class SshSession;
class TransferList;

// The remote side of the Files panel: one folder at a time, folders first.
// All SFTP work runs on the session's SSH thread; results come back queued.
class FileBrowser : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QString home READ home NOTIFY pathChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QObject *transfers READ transfersObject CONSTANT)

public:
    enum Roles { NameRole = Qt::UserRole + 1, IsDirRole, IsLinkRole, SizeTextRole, ModifiedTextRole,
                 PermissionsRole, PathRole, KindRole };

    struct Entry {
        QString name;
        bool dir = false, link = false;
        quint64 size = 0;
        qint64 mtime = 0;
        quint32 permissions = 0;
    };

    FileBrowser(SshSession *session, TransferList *transfers, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString path() const { return m_path; }
    QString home() const { return m_home; }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool on);
    int count() const { return m_visible.size(); }
    QObject *transfersObject() const;

    // Navigation. An empty path is the home folder.
    Q_INVOKABLE void open(const QString &path);
    Q_INVOKABLE void openChild(const QString &name);
    Q_INVOKABLE void up();
    Q_INVOKABLE void goHome() { open(m_home); }
    Q_INVOKABLE void refresh() { open(m_path); }
    Q_INVOKABLE void clearError();

    // Changes in the current folder.
    Q_INVOKABLE void makeFolder(const QString &name);
    Q_INVOKABLE void rename(const QString &from, const QString &to);
    Q_INVOKABLE void remove(const QStringList &names);

    // Transfers. downloadTo: empty = the Downloads folder.
    Q_INVOKABLE void download(const QStringList &names, const QUrl &downloadTo = {});
    // Local files or folders (file:// URLs from a drop or a dialog) into the current folder.
    Q_INVOKABLE void upload(const QList<QUrl> &urls);
    // Names in the current folder that an upload of these local items would replace.
    Q_INVOKABLE QStringList conflicts(const QList<QUrl> &urls) const;

    Q_INVOKABLE QString childPath(const QString &name) const;
    Q_INVOKABLE void copyPath(const QString &name) const;
    // Types `cd <folder>` in the terminal.
    Q_INVOKABLE void changeTerminalFolder(const QString &name);

    // From the session.
    void connectionChanged(bool connected);

signals:
    void pathChanged();
    void loadingChanged();
    void errorChanged();
    void showHiddenChanged();
    void countChanged();
    // A short message for the user ("Folder created", "3 items deleted").
    void notice(const QString &text);

private:
    bool hasFolder() const;      // a listing has arrived, so m_path is an absolute folder
    bool requireFolder();        // same, else shows an error
    void applyListing(const QString &path, const QVector<Entry> &entries, const QString &error);
    void rebuildVisible();
    void setLoading(bool on);
    void setError(const QString &e);
    // Runs a job on the SSH thread; false (with an error shown) when not connected.
    bool post(std::function<void(SftpWorker &)> job);

    SshSession *m_session;
    TransferList *m_transfers;
    QString m_path, m_home;
    QVector<Entry> m_entries;
    QVector<int> m_visible;
    bool m_loading = false;
    bool m_showHidden = false;
    bool m_connected = false;
    QString m_pendingOpen;        // a folder asked for before the connection was up
    bool m_hasPendingOpen = false;
    QString m_error;
    int m_request = 0; // newest listing request; older answers are dropped
};
