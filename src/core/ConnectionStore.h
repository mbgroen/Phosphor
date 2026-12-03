#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QVariantMap>
#include <QVector>

// Holds every saved connection. Each connection is a QVariantMap so QML can
// edit it as a plain JavaScript object; protocol options live in nested maps
// ("vnc", "rdp", "ssh"). Data is stored as JSON in the app data folder on
// this computer only.
class ConnectionStore : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countsChanged)
    Q_PROPERTY(int favoriteCount READ favoriteCount NOTIFY countsChanged)
    Q_PROPERTY(QVariantList groups READ groups NOTIFY countsChanged)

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
    };

    explicit ConnectionStore(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    int favoriteCount() const;
    QVariantList groups() const;

    Q_INVOKABLE QVariantMap get(const QString &id) const;
    Q_INVOKABLE QVariantMap newConnection(const QString &proto = QStringLiteral("vnc")) const;
    // Inserts or updates; returns the id.
    Q_INVOKABLE QString save(const QVariantMap &connection);
    Q_INVOKABLE QString duplicate(const QString &id);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void toggleFavorite(const QString &id);
    Q_INVOKABLE void markConnected(const QString &id);
    Q_INVOKABLE int defaultPort(const QString &proto) const;

    Q_INVOKABLE int importRdpFile(const QUrl &file);
    Q_INVOKABLE bool exportRdpFile(const QString &id, const QUrl &file) const;

    static QString relativeTime(const QDateTime &when);

signals:
    void countsChanged();

private:
    int indexOf(const QString &id) const;
    QVariantMap normalized(QVariantMap c) const;
    void load();
    void persist() const;
    QString filePath() const;

    QVector<QVariantMap> m_items;
};
