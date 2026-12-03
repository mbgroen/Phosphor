#include "ConnectionFilter.h"
#include "ConnectionStore.h"

ConnectionFilter::ConnectionFilter(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    sort(0);
    connect(this, &QAbstractItemModel::rowsInserted, this, &ConnectionFilter::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &ConnectionFilter::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &ConnectionFilter::countChanged);
    connect(this, &QAbstractItemModel::layoutChanged, this, &ConnectionFilter::countChanged);
}

void ConnectionFilter::setSection(const QString &s)
{
    if (s == m_section) return;
    m_section = s;
    beginFilterChange();
    endFilterChange();
    emit sectionChanged();
    emit countChanged();
}

void ConnectionFilter::setSearch(const QString &s)
{
    if (s == m_search) return;
    m_search = s;
    beginFilterChange();
    endFilterChange();
    emit searchChanged();
    emit countChanged();
}

QString ConnectionFilter::idAt(int row) const
{
    return data(index(row, 0), ConnectionStore::IdRole).toString();
}

bool ConnectionFilter::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    if (m_section == QLatin1String("favorites") && !idx.data(ConnectionStore::FavoriteRole).toBool())
        return false;
    if (m_section.startsWith(QLatin1String("group:"))
        && idx.data(ConnectionStore::GroupRole).toString() != m_section.mid(6))
        return false;

    const QString q = m_search.trimmed();
    if (q.isEmpty()) return true;
    for (int role : {int(ConnectionStore::NameRole), int(ConnectionStore::HostRole),
                     int(ConnectionStore::UsernameRole), int(ConnectionStore::GroupRole)})
        if (idx.data(role).toString().contains(q, Qt::CaseInsensitive))
            return true;
    return false;
}

bool ConnectionFilter::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    return QString::localeAwareCompare(left.data(ConnectionStore::NameRole).toString(),
                                       right.data(ConnectionStore::NameRole).toString()) < 0;
}
