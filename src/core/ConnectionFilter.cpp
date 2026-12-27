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

// Qt 6.9 and later want the change announced; Debian 13 has Qt 6.8.
void ConnectionFilter::refilter()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    beginFilterChange();
    endFilterChange();
#else
    invalidateRowsFilter();
#endif
}

void ConnectionFilter::setSection(const QString &s)
{
    if (s == m_section) return;
    m_section = s;
    refilter();
    invalidate(); // sort order depends on the section
    emit sectionChanged();
    emit countChanged();
}

void ConnectionFilter::setProto(const QString &p)
{
    if (p == m_proto) return;
    m_proto = p;
    refilter();
    emit protoChanged();
    emit countChanged();
}

void ConnectionFilter::setSearch(const QString &s)
{
    if (s == m_search) return;
    m_search = s;
    refilter();
    emit searchChanged();
    emit countChanged();
}

void ConnectionFilter::setOnlineOnly(bool on)
{
    if (on == m_onlineOnly) return;
    m_onlineOnly = on;
    refilter();
    emit onlineOnlyChanged();
    emit countChanged();
}

QString ConnectionFilter::idAt(int row) const
{
    return data(index(row, 0), ConnectionStore::IdRole).toString();
}

bool ConnectionFilter::isOnline(const QModelIndex &idx)
{
    return idx.data(ConnectionStore::ReachableRole).toString() == QLatin1String("online");
}

int ConnectionFilter::hiddenOffline() const
{
    if (!m_onlineOnly || !sourceModel()) return 0;
    int n = 0;
    for (int r = 0, rows = sourceModel()->rowCount(); r < rows; ++r) {
        const QModelIndex idx = sourceModel()->index(r, 0);
        if (!isOnline(idx) && acceptsIgnoringOnline(idx)) ++n;
    }
    return n;
}

bool ConnectionFilter::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    if (m_onlineOnly && !isOnline(idx)) // unknown (not checked yet) counts as not online
        return false;
    return acceptsIgnoringOnline(idx);
}

bool ConnectionFilter::acceptsIgnoringOnline(const QModelIndex &idx) const
{
    if (m_section == QLatin1String("favorites") && !idx.data(ConnectionStore::FavoriteRole).toBool())
        return false;
    if (m_section.startsWith(QLatin1String("group:"))
        && idx.data(ConnectionStore::GroupRole).toString() != m_section.mid(6))
        return false;
    if (m_section == QLatin1String("recent") && idx.data(ConnectionStore::LastConnectedRole).toString().isEmpty())
        return false;
    if (!m_proto.isEmpty() && idx.data(ConnectionStore::ProtoRole).toString() != m_proto)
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
    if (m_section == QLatin1String("recent")) // most recent first
        return left.data(ConnectionStore::LastConnectedRole).toString()
             > right.data(ConnectionStore::LastConnectedRole).toString();
    return QString::localeAwareCompare(left.data(ConnectionStore::NameRole).toString(),
                                       right.data(ConnectionStore::NameRole).toString()) < 0;
}
