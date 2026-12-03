#pragma once

#include <QSortFilterProxyModel>

// Filters the connection list for the sidebar section ("all", "favorites",
// "group:<name>") and the search field (name, server or user).
class ConnectionFilter : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(QString section READ section WRITE setSection NOTIFY sectionChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit ConnectionFilter(QObject *parent = nullptr);

    QString section() const { return m_section; }
    void setSection(const QString &s);
    QString search() const { return m_search; }
    void setSearch(const QString &s);
    int count() const { return rowCount(); }

    Q_INVOKABLE QString idAt(int row) const;

signals:
    void sectionChanged();
    void searchChanged();
    void countChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    QString m_section = QStringLiteral("all");
    QString m_search;
};
