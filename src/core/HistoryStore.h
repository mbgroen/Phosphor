#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QVector>

// Log of past sessions: when, how long and how it ended.
class HistoryStore : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY summaryChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY summaryChanged)

public:
    struct Entry {
        QString id;
        QString connectionId;
        QString name;
        QString server;
        QString proto;
        QDateTime started;
        QDateTime ended;
        QString outcome; // completed | unreachable | lost | auth | failed
        QString detail;
    };

    enum Roles { NameRole = Qt::UserRole + 1, ServerRole, ProtoRole, StartedRole, DurationRole, OutcomeRole, OutcomeTextRole, DetailRole,
                 ConnectionIdRole, DayRole, TimeRole };

    explicit HistoryStore(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    QString summary() const;

    // Returns an entry id; call finish() when the session ends.
    QString begin(const QString &connectionId, const QString &name, const QString &server, const QString &proto);
    void finish(const QString &entryId, const QString &outcome, const QString &detail = {});

    Q_INVOKABLE void clear();

    static QString formatDuration(qint64 secs);

signals:
    void summaryChanged();

private:
    void load();
    void persist() const;
    QString filePath() const;

    QVector<Entry> m_items; // newest first
};
