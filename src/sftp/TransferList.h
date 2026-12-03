#pragma once

#include <QAbstractListModel>
#include <QVector>
#include <atomic>
#include <memory>

// Uploads and downloads of one SSH session, newest first, for the Files
// panel. Progress arrives from the SSH thread.
class TransferList : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int activeCount READ activeCount NOTIFY countChanged)

public:
    enum Roles { IdRole = Qt::UserRole + 1, NameRole, UploadRole, ProgressRole, StateRole, DetailRole, ErrorRole };

    explicit TransferList(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    int activeCount() const;

    // UI thread: a new transfer, shown as "Preparing…" until it starts.
    quint64 add(const QString &name, bool upload, const QString &localPath, const QString &remoteDir,
                std::shared_ptr<std::atomic_bool> cancel);
    void setTotal(quint64 id, quint64 total);
    // From the SSH thread (queued).
    void progress(quint64 id, quint64 done, quint64 total, int fileIndex);
    void finished(quint64 id, quint64 done, const QString &state, const QString &error);
    // Marks everything still running as failed (connection gone).
    void failActive(const QString &reason);

    Q_INVOKABLE void cancel(quint64 id);
    Q_INVOKABLE void reveal(quint64 id);
    Q_INVOKABLE void clearFinished();

signals:
    void countChanged();
    // An upload or download ended; the browser refreshes the folder.
    void transferEnded(bool upload, const QString &remoteDir, const QString &state);

private:
    struct Item {
        quint64 id = 0;
        QString name;
        bool upload = false;
        QString localPath;
        QString remoteDir;
        quint64 done = 0, total = 0;
        QString state = QStringLiteral("preparing"); // preparing, running, done, failed, cancelled
        QString error;
        qint64 startedAt = 0, endedAt = 0;
        std::shared_ptr<std::atomic_bool> cancel;
    };
    int indexOf(quint64 id) const;
    QString detail(const Item &t) const;

    QVector<Item> m_items;
    quint64 m_nextId = 1;
};
