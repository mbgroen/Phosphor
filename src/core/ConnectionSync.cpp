#include "ConnectionSync.h"
#include "ConnectionStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QUuid>

namespace {
const char *kFormat = "phosphor-sync";
}

ConnectionSync::ConnectionSync(ConnectionStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
    QSettings settings;
    m_device = settings.value(QStringLiteral("sync/device")).toString();
    if (m_device.isEmpty()) {
        m_device = QUuid::createUuid().toString(QUuid::WithoutBraces);
        settings.setValue(QStringLiteral("sync/device"), m_device);
    }
    m_folder = settings.value(QStringLiteral("sync/folder")).toString();

    m_poll.setInterval(30000);
    connect(&m_poll, &QTimer::timeout, this, &ConnectionSync::syncNow);
    m_writeSoon.setSingleShot(true);
    m_writeSoon.setInterval(800);
    connect(&m_writeSoon, &QTimer::timeout, this, &ConnectionSync::writeOwn);
    m_readSoon.setSingleShot(true);
    m_readSoon.setInterval(500);
    connect(&m_readSoon, &QTimer::timeout, this, &ConnectionSync::readOthers);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_readSoon, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_readSoon, qOverload<>(&QTimer::start));
    connect(m_store, &ConnectionStore::edited, this, [this] { if (enabled()) m_writeSoon.start(); });

    if (enabled()) {
        watch();
        m_poll.start();
        syncNow();
    }
}

QString ConnectionSync::folderName() const
{
    if (m_folder.isEmpty()) return {};
    const QString name = QFileInfo(m_folder).fileName();
    // iCloud Drive's folder on a Mac has an unfriendly name.
    if (name == QLatin1String("com~apple~CloudDocs")) return tr("iCloud Drive");
    return name.isEmpty() ? m_folder : name;
}

QString ConnectionSync::syncDir() const
{
    return m_folder + QStringLiteral("/Phosphor");
}

QString ConnectionSync::ownFile() const
{
    return syncDir() + QLatin1Char('/') + m_device + QStringLiteral(".json");
}

void ConnectionSync::start(const QUrl &folder)
{
    const QString path = folder.isLocalFile() ? folder.toLocalFile() : folder.toString();
    if (path.isEmpty()) return;
    m_folder = QDir::cleanPath(path);
    QSettings().setValue(QStringLiteral("sync/folder"), m_folder);
    emit changed();
    watch();
    m_poll.start();
    syncNow();
}

void ConnectionSync::stop()
{
    if (!enabled()) return;
    m_poll.stop();
    m_writeSoon.stop();
    m_readSoon.stop();
    if (!m_watcher.files().isEmpty()) m_watcher.removePaths(m_watcher.files());
    if (!m_watcher.directories().isEmpty()) m_watcher.removePaths(m_watcher.directories());
    QFile::remove(ownFile());
    m_folder.clear();
    QSettings().remove(QStringLiteral("sync/folder"));
    m_status.clear();
    m_problem = false;
    emit changed();
}

void ConnectionSync::syncNow()
{
    if (!enabled()) return;
    readOthers();
}

void ConnectionSync::watch()
{
    if (!m_watcher.directories().isEmpty()) m_watcher.removePaths(m_watcher.directories());
    if (QFileInfo::exists(syncDir())) m_watcher.addPath(syncDir());
}

void ConnectionSync::setStatus(const QString &text, bool problem)
{
    if (text == m_status && problem == m_problem) return;
    m_status = text;
    m_problem = problem;
    emit changed();
}

void ConnectionSync::readOthers()
{
    if (!enabled()) return;
    if (!QFileInfo(m_folder).isDir()) {
        setStatus(tr("Can't find the folder. Is it still there, and is the drive or share connected?"), true);
        return;
    }
    if (!QDir().mkpath(syncDir())) {
        setStatus(tr("Can't write to the folder."), true);
        return;
    }
    if (m_watcher.directories().isEmpty()) watch();

    int others = 0;
    bool changed = false;
    const QFileInfoList files = QDir(syncDir()).entryInfoList({QStringLiteral("*.json")}, QDir::Files);
    for (const QFileInfo &fi : files) {
        if (fi.completeBaseName() == m_device) continue;
        QFile f(fi.filePath());
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        if (root.value("format").toString() != QLatin1String(kFormat)) continue; // half-synced or not ours
        if (root.value("version").toInt() > 1) continue;                      // from a newer Phosphor
        ++others;
        if (m_store->applySync(root.value("connections").toArray().toVariantList(),
                               root.value("deleted").toObject().toVariantMap()))
            changed = true;
    }
    // Our own file shows what we have now, merged.
    if (changed || !QFileInfo::exists(ownFile())) writeOwn();
    const QString when = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm"));
    setStatus(others == 0 ? tr("Waiting for your other computers (checked at %1).").arg(when)
              : others == 1 ? tr("In sync with 1 other computer (checked at %1).").arg(when)
                            : tr("In sync with %1 other computers (checked at %2).").arg(others).arg(when),
              false);
}

void ConnectionSync::writeOwn()
{
    if (!enabled()) return;
    if (!QDir().mkpath(syncDir())) {
        setStatus(tr("Can't write to the folder."), true);
        return;
    }
    const QVariantMap snap = m_store->syncSnapshot();
    QJsonObject root{
        {"format", kFormat},
        {"version", 1},
        {"device", m_device},
        {"written", ConnectionStore::nowStamp()},
        {"connections", QJsonValue::fromVariant(snap.value("connections"))},
        {"deleted", QJsonObject::fromVariantMap(snap.value("deleted").toMap())},
    };
    QSaveFile f(ownFile());
    // Cloud folders often can't do the write-then-rename QSaveFile prefers.
    f.setDirectWriteFallback(true);
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(root).toJson()) < 0 || !f.commit()) {
        setStatus(tr("Can't write to the folder."), true);
        return;
    }
    if (m_watcher.directories().isEmpty()) watch();
}
