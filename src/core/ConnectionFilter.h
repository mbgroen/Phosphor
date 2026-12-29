#pragma once

#include <QSortFilterProxyModel>

// Filters the connection list for the sidebar section ("all", "favorites",
// "group:<name>"), the protocol chips, the "Online" chip and the search
// field (name, server or user).
class ConnectionFilter : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(QString section READ section WRITE setSection NOTIFY sectionChanged)
    Q_PROPERTY(QString proto READ proto WRITE setProto NOTIFY protoChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    Q_PROPERTY(bool onlineOnly READ onlineOnly WRITE setOnlineOnly NOTIFY onlineOnlyChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // Connections the other filters let through that the online filter hides.
    Q_PROPERTY(int hiddenOffline READ hiddenOffline NOTIFY countChanged)

public:
    explicit ConnectionFilter(QObject *parent = nullptr);

    QString section() const { return m_section; }
    void setSection(const QString &s);
    QString proto() const { return m_proto; } // "" = all protocols
    void setProto(const QString &p);
    QString search() const { return m_search; }
    void setSearch(const QString &s);
    // Only computers that answer right now; not yet checked counts as not online.
    bool onlineOnly() const { return m_onlineOnly; }
    void setOnlineOnly(bool on);
    int count() const { return rowCount(); }
    int hiddenOffline() const;

    Q_INVOKABLE QString idAt(int row) const;

signals:
    void sectionChanged();
    void searchChanged();
    void protoChanged();
    void onlineOnlyChanged();
    void countChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    void refilter();
    bool acceptsIgnoringOnline(const QModelIndex &idx) const;
    static bool isOnline(const QModelIndex &idx);

    QString m_section = QStringLiteral("all");
    QString m_search;
    QString m_proto;
    bool m_onlineOnly = false;
};
