#include "HistoryStore.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

namespace {
constexpr int kMaxEntries = 500;

QString outcomeText(const QString &o)
{
    if (o == QLatin1String("completed")) return QStringLiteral("Completed");
    if (o == QLatin1String("unreachable")) return QStringLiteral("Unreachable");
    if (o == QLatin1String("lost")) return QStringLiteral("Connection lost");
    if (o == QLatin1String("auth")) return QStringLiteral("Wrong password");
    if (o == QLatin1String("active")) return QStringLiteral("In progress");
    return QStringLiteral("Failed");
}
} // namespace

HistoryStore::HistoryStore(QObject *parent)
    : QAbstractListModel(parent)
{
    load();
}

int HistoryStore::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant HistoryStore::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) return {};
    const Entry &e = m_items.at(index.row());
    switch (role) {
    case NameRole: return e.name;
    case ServerRole: return e.server;
    case ProtoRole: return e.proto;
    case StartedRole:
        return QLocale().toString(e.started, QStringLiteral("MMM d, yyyy 'at' HH:mm"));
    case DurationRole:
        if (!e.ended.isValid() || (e.outcome != QLatin1String("completed") && e.outcome != QLatin1String("lost")))
            return QStringLiteral("—");
        return formatDuration(e.started.secsTo(e.ended));
    case OutcomeRole: return e.outcome;
    case OutcomeTextRole: return outcomeText(e.outcome);
    case DetailRole: return e.detail;
    case ConnectionIdRole: return e.connectionId;
    case DayRole: {
        const QDate d = e.started.date();
        const QDate today = QDate::currentDate();
        if (d == today) return QStringLiteral("Today");
        if (d == today.addDays(-1)) return QStringLiteral("Yesterday");
        if (d.daysTo(today) < 7) return QLocale().toString(d, QStringLiteral("dddd"));
        return QLocale().toString(d, d.year() == today.year() ? QStringLiteral("dddd d MMMM") : QStringLiteral("d MMMM yyyy"));
    }
    case TimeRole: return QLocale().toString(e.started.time(), QLocale::ShortFormat);
    }
    return {};
}

QHash<int, QByteArray> HistoryStore::roleNames() const
{
    return {{NameRole, "name"}, {ServerRole, "server"}, {ProtoRole, "proto"}, {StartedRole, "started"},
            {DurationRole, "duration"}, {OutcomeRole, "outcome"}, {OutcomeTextRole, "outcomeText"},
            {DetailRole, "detail"}, {ConnectionIdRole, "connectionId"}, {DayRole, "day"}, {TimeRole, "time"}};
}

QString HistoryStore::summary() const
{
    qint64 total = 0;
    int failed = 0;
    for (const Entry &e : m_items) {
        if (e.ended.isValid() && (e.outcome == QLatin1String("completed") || e.outcome == QLatin1String("lost")))
            total += e.started.secsTo(e.ended);
        if (e.outcome != QLatin1String("completed") && e.outcome != QLatin1String("active"))
            ++failed;
    }
    QString s = QStringLiteral("%1 session%2").arg(m_items.size()).arg(m_items.size() == 1 ? "" : "s");
    if (total > 0) s += QStringLiteral(" · %1 in total").arg(formatDuration(total));
    if (failed > 0) s += QStringLiteral(" · %1 failed").arg(failed);
    return s;
}

QString HistoryStore::begin(const QString &connectionId, const QString &name, const QString &server, const QString &proto)
{
    Entry e;
    e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    e.connectionId = connectionId;
    e.name = name;
    e.server = server;
    e.proto = proto;
    e.started = QDateTime::currentDateTime();
    e.outcome = QStringLiteral("active");
    beginInsertRows({}, 0, 0);
    m_items.prepend(e);
    endInsertRows();
    if (m_items.size() > kMaxEntries) {
        beginRemoveRows({}, kMaxEntries, m_items.size() - 1);
        m_items.resize(kMaxEntries);
        endRemoveRows();
    }
    persist();
    emit summaryChanged();
    return e.id;
}

void HistoryStore::finish(const QString &entryId, const QString &outcome, const QString &detail)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].id != entryId) continue;
        if (m_items[i].outcome != QLatin1String("active")) return; // already finished
        m_items[i].ended = QDateTime::currentDateTime();
        m_items[i].outcome = outcome;
        m_items[i].detail = detail;
        emit dataChanged(index(i), index(i));
        persist();
        emit summaryChanged();
        return;
    }
}

void HistoryStore::clear()
{
    beginResetModel();
    m_items.clear();
    endResetModel();
    persist();
    emit summaryChanged();
}

QString HistoryStore::formatDuration(qint64 secs)
{
    if (secs < 60) return QStringLiteral("%1 sec").arg(secs);
    const qint64 h = secs / 3600, m = (secs % 3600) / 60;
    if (h == 0) return QStringLiteral("%1 min").arg(m);
    return QStringLiteral("%1 hr, %2 min").arg(h).arg(m);
}

QString HistoryStore::filePath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/history.json");
}

void HistoryStore::load()
{
    QFile f(filePath());
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonArray arr = QJsonDocument::fromJson(f.readAll()).object().value("sessions").toArray();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        Entry e;
        e.id = o.value("id").toString();
        e.connectionId = o.value("connectionId").toString();
        e.name = o.value("name").toString();
        e.server = o.value("server").toString();
        e.proto = o.value("proto").toString();
        e.started = QDateTime::fromString(o.value("started").toString(), Qt::ISODate);
        e.ended = QDateTime::fromString(o.value("ended").toString(), Qt::ISODate);
        e.outcome = o.value("outcome").toString();
        if (e.outcome == QLatin1String("active")) e.outcome = QStringLiteral("lost"); // app quit mid-session
        e.detail = o.value("detail").toString();
        m_items.append(e);
    }
}

void HistoryStore::persist() const
{
    QJsonArray arr;
    for (const Entry &e : m_items)
        arr.append(QJsonObject{{"id", e.id}, {"connectionId", e.connectionId}, {"name", e.name},
                               {"server", e.server}, {"proto", e.proto},
                               {"started", e.started.toString(Qt::ISODate)},
                               {"ended", e.ended.toString(Qt::ISODate)},
                               {"outcome", e.outcome}, {"detail", e.detail}});
    QSaveFile f(filePath());
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(QJsonObject{{"version", 1}, {"sessions", arr}}).toJson());
    f.commit();
}
