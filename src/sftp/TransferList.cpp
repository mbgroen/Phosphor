#include "TransferList.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QFileInfo>
#include <QLocale>
#include <QDir>
#include <QProcess>
#include <QUrl>

namespace {
QString bytes(quint64 n)
{
    return QLocale(QLocale::English).formattedDataSize(qint64(n), n < 1000 * 1000 ? 0 : 1, QLocale::DataSizeSIFormat);
}

QString duration(qint64 ms)
{
    const qint64 s = qMax<qint64>(1, (ms + 500) / 1000);
    if (s < 60) return QObject::tr("%1 s").arg(s);
    if (s < 3600) return QObject::tr("%1 min %2 s").arg(s / 60).arg(s % 60);
    return QObject::tr("%1 h %2 min").arg(s / 3600).arg((s % 3600) / 60);
}
} // namespace

TransferList::TransferList(QObject *parent)
    : QAbstractListModel(parent)
{
}

int TransferList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant TransferList::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) return {};
    const Item &t = m_items.at(index.row());
    switch (role) {
    case IdRole: return t.id;
    case NameRole: return t.name;
    case UploadRole: return t.upload;
    case ProgressRole: return t.total ? qMin(1.0, double(t.done) / double(t.total)) : (t.state == QLatin1String("done") ? 1.0 : 0.0);
    case StateRole: return t.state;
    case DetailRole: return detail(t);
    case ErrorRole: return t.error;
    }
    return {};
}

QHash<int, QByteArray> TransferList::roleNames() const
{
    return {{IdRole, "transferId"}, {NameRole, "name"}, {UploadRole, "upload"}, {ProgressRole, "progress"},
            {StateRole, "state"}, {DetailRole, "detail"}, {ErrorRole, "error"}};
}

int TransferList::activeCount() const
{
    int n = 0;
    for (const Item &t : m_items)
        if (t.state == QLatin1String("preparing") || t.state == QLatin1String("running")) ++n;
    return n;
}

QString TransferList::detail(const Item &t) const
{
    const QString of = t.total ? tr("%1 of %2").arg(bytes(t.done), bytes(t.total)) : bytes(t.done);
    if (t.state == QLatin1String("preparing")) return tr("Preparing…");
    if (t.state == QLatin1String("running")) {
        const qint64 ms = QDateTime::currentMSecsSinceEpoch() - t.startedAt;
        if (ms > 700 && t.done > 0) {
            const double rate = double(t.done) * 1000.0 / double(ms);
            QString s = of + QStringLiteral("  ·  ") + bytes(quint64(rate)) + tr("/s");
            if (t.total > t.done && rate > 0)
                s += QStringLiteral("  ·  ") + tr("%1 left").arg(duration(qint64(double(t.total - t.done) * 1000.0 / rate)));
            return s;
        }
        return of;
    }
    if (t.state == QLatin1String("done")) {
        const QString where = t.upload ? tr("Uploaded") : tr("Downloaded");
        return tr("%1 %2 in %3").arg(where, bytes(t.done), duration(t.endedAt - t.startedAt));
    }
    if (t.state == QLatin1String("cancelled")) return tr("Cancelled");
    return t.error.isEmpty() ? tr("Failed") : t.error;
}

int TransferList::indexOf(quint64 id) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items.at(i).id == id) return i;
    return -1;
}

quint64 TransferList::add(const QString &name, bool upload, const QString &localPath, const QString &remoteDir,
                          std::shared_ptr<std::atomic_bool> cancel)
{
    Item t;
    t.id = m_nextId++;
    t.name = name;
    t.upload = upload;
    t.localPath = localPath;
    t.remoteDir = remoteDir;
    t.cancel = std::move(cancel);
    t.startedAt = QDateTime::currentMSecsSinceEpoch();
    beginInsertRows({}, 0, 0);
    m_items.prepend(t);
    endInsertRows();
    emit countChanged();
    return t.id;
}

void TransferList::setTotal(quint64 id, quint64 total)
{
    const int i = indexOf(id);
    if (i < 0) return;
    m_items[i].total = total;
    emit dataChanged(index(i), index(i));
}

void TransferList::progress(quint64 id, quint64 done, quint64 total, int fileIndex)
{
    Q_UNUSED(fileIndex)
    const int i = indexOf(id);
    if (i < 0) return;
    Item &t = m_items[i];
    if (t.state == QLatin1String("preparing")) {
        t.state = QStringLiteral("running");
        t.startedAt = QDateTime::currentMSecsSinceEpoch();
        emit countChanged();
    }
    t.done = done;
    if (total) t.total = total;
    emit dataChanged(index(i), index(i));
}

void TransferList::finished(quint64 id, quint64 done, const QString &state, const QString &error)
{
    const int i = indexOf(id);
    if (i < 0) return;
    Item &t = m_items[i];
    if (t.state == QLatin1String("done") || t.state == QLatin1String("failed") || t.state == QLatin1String("cancelled"))
        return;
    t.done = done;
    t.state = state;
    t.error = error;
    t.endedAt = QDateTime::currentMSecsSinceEpoch();
    emit dataChanged(index(i), index(i));
    emit countChanged();
    emit transferEnded(t.upload, t.remoteDir, state);
}

void TransferList::failActive(const QString &reason)
{
    for (const Item &t : std::as_const(m_items))
        if (t.state == QLatin1String("preparing") || t.state == QLatin1String("running"))
            finished(t.id, t.done, QStringLiteral("failed"), reason);
}

void TransferList::cancel(quint64 id)
{
    const int i = indexOf(id);
    if (i < 0) return;
    if (m_items[i].cancel) m_items[i].cancel->store(true);
}

void TransferList::reveal(quint64 id)
{
    const int i = indexOf(id);
    if (i < 0) return;
    const QString path = m_items.at(i).localPath;
#if defined(Q_OS_MACOS)
    if (QFileInfo::exists(path)) {
        QProcess::startDetached(QStringLiteral("/usr/bin/open"), {QStringLiteral("-R"), path});
        return;
    }
#elif defined(Q_OS_WIN)
    if (QFileInfo::exists(path)) {
        QProcess::startDetached(QStringLiteral("explorer.exe"),
                                {QStringLiteral("/select,") + QDir::toNativeSeparators(path)});
        return;
    }
#endif
    const QFileInfo fi(path);
    QDesktopServices::openUrl(QUrl::fromLocalFile(fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath()));
}

void TransferList::clearFinished()
{
    for (int i = m_items.size() - 1; i >= 0; --i) {
        const QString &s = m_items.at(i).state;
        if (s == QLatin1String("preparing") || s == QLatin1String("running")) continue;
        beginRemoveRows({}, i, i);
        m_items.removeAt(i);
        endRemoveRows();
    }
    emit countChanged();
}
