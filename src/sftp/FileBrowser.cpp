#include "FileBrowser.h"

#include "sessions/SshSession.h"
#include "sftp/SftpWorker.h"
#include "sftp/TransferList.h"
#include "terminal/Terminal.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace {

// Remote paths are always absolute: a relative one would land in whatever
// folder the server starts in (usually home).
QString joinPath(const QString &dir, const QString &name)
{
    Q_ASSERT(dir.startsWith(QLatin1Char('/')));
    return dir.endsWith(QLatin1Char('/')) ? dir + name : dir + QLatin1Char('/') + name;
}

QString parentOf(const QString &path)
{
    if (path == QLatin1String("/") || path.isEmpty()) return QStringLiteral("/");
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    return slash <= 0 ? QStringLiteral("/") : path.left(slash);
}

QString permissionString(quint32 p, bool dir, bool link)
{
    QString s(10, QLatin1Char('-'));
    s[0] = link ? QLatin1Char('l') : dir ? QLatin1Char('d') : QLatin1Char('-');
    const char *rwx = "rwxrwxrwx";
    for (int i = 0; i < 9; ++i)
        if (p & (0400 >> i)) s[i + 1] = QLatin1Char(rwx[i]);
    return s;
}

QString modifiedText(qint64 secs)
{
    if (secs <= 0) return {};
    const QDateTime dt = QDateTime::fromSecsSinceEpoch(secs);
    const QLocale en(QLocale::English);
    const QDate today = QDate::currentDate();
    if (dt.date() == today) return QObject::tr("Today %1").arg(en.toString(dt.time(), QStringLiteral("HH:mm")));
    if (dt.date() == today.addDays(-1)) return QObject::tr("Yesterday %1").arg(en.toString(dt.time(), QStringLiteral("HH:mm")));
    if (dt.date().year() == today.year()) return en.toString(dt, QStringLiteral("d MMM HH:mm"));
    return en.toString(dt, QStringLiteral("d MMM yyyy"));
}

QString kindOf(const FileBrowser::Entry &e)
{
    if (e.dir) return QStringLiteral("folder");
    const QString ext = QFileInfo(e.name).suffix().toLower();
    static const QSet<QString> image{"png", "jpg", "jpeg", "gif", "webp", "svg", "bmp", "heic", "tif", "tiff"};
    static const QSet<QString> archive{"zip", "gz", "tgz", "xz", "bz2", "7z", "rar", "tar", "zst", "deb", "img", "iso"};
    static const QSet<QString> code{"sh", "py", "c", "cpp", "h", "js", "ts", "json", "yaml", "yml", "toml", "conf",
                                    "cfg", "ini", "xml", "html", "css", "rs", "go", "service", "md", "txt", "log"};
    if (image.contains(ext)) return QStringLiteral("image");
    if (archive.contains(ext)) return QStringLiteral("archive");
    if (code.contains(ext) || e.name.startsWith(QLatin1Char('.'))) return QStringLiteral("text");
    if (e.permissions & 0111) return QStringLiteral("exec");
    return QStringLiteral("file");
}

// A name in `dir` that isn't taken yet: "photo.jpg", "photo (1).jpg", …
QString uniqueLocalPath(const QString &dir, const QString &name, QSet<QString> &taken)
{
    // "archive.tar.gz" → "archive (1).tar.gz"; ".bashrc" → ".bashrc (1)"
    const int dot = name.indexOf(QLatin1Char('.'), 1);
    const QString stem = dot > 0 ? name.left(dot) : name;
    const QString suffix = dot > 0 ? name.mid(dot) : QString();
    QString candidate = QDir(dir).filePath(name);
    for (int n = 1; QFileInfo::exists(candidate) || taken.contains(candidate); ++n)
        candidate = QDir(dir).filePath(QStringLiteral("%1 (%2)%3").arg(stem).arg(n).arg(suffix));
    taken.insert(candidate);
    return candidate;
}

// Lists a remote folder; links are followed to see whether they are folders.
bool listDir(sftp_session s, const QString &path, QVector<FileBrowser::Entry> *out)
{
    sftp_dir dir = sftp_opendir(s, path.toUtf8().constData());
    if (!dir) return false;
    while (sftp_attributes a = sftp_readdir(s, dir)) {
        const QString name = QString::fromUtf8(a->name);
        if (name != QLatin1String(".") && name != QLatin1String("..")) {
            FileBrowser::Entry e;
            e.name = name;
            e.link = a->type == SSH_FILEXFER_TYPE_SYMLINK;
            e.dir = a->type == SSH_FILEXFER_TYPE_DIRECTORY;
            e.size = a->size;
            e.mtime = a->mtime;
            e.permissions = a->permissions;
            if (e.link) {
                if (sftp_attributes t = sftp_stat(s, joinPath(path, name).toUtf8().constData())) {
                    e.dir = t->type == SSH_FILEXFER_TYPE_DIRECTORY;
                    e.size = t->size;
                    sftp_attributes_free(t);
                }
            }
            out->append(e);
        }
        sftp_attributes_free(a);
    }
    const bool ok = sftp_dir_eof(dir);
    sftp_closedir(dir);
    return ok;
}

// Collects everything under a remote folder for a download.
bool walkRemote(sftp_session s, const QString &remote, const QString &local, QVector<SftpTransfer::Item> *items,
                quint64 *total, const std::atomic_bool &cancel)
{
    items->append({remote, local, 0, 0, true});
    QVector<FileBrowser::Entry> entries;
    if (!listDir(s, remote, &entries)) return false;
    for (const FileBrowser::Entry &e : std::as_const(entries)) {
        if (cancel) return true;
        const QString r = joinPath(remote, e.name), l = QDir(local).filePath(e.name);
        if (e.dir) {
            if (e.link) continue; // don't follow folder links: they can loop
            if (!walkRemote(s, r, l, items, total, cancel)) return false;
        } else {
            items->append({r, l, e.size, e.mtime, false});
            *total += e.size;
        }
    }
    return true;
}

// Deletes a remote file or folder (with everything in it).
bool removeRemote(sftp_session s, const QString &path, bool dir)
{
    if (!dir) return sftp_unlink(s, path.toUtf8().constData()) == SSH_OK;
    QVector<FileBrowser::Entry> entries;
    if (!listDir(s, path, &entries)) return false;
    for (const FileBrowser::Entry &e : std::as_const(entries))
        if (!removeRemote(s, joinPath(path, e.name), e.dir && !e.link)) return false;
    return sftp_rmdir(s, path.toUtf8().constData()) == SSH_OK;
}

} // namespace

FileBrowser::FileBrowser(SshSession *session, TransferList *transfers, QObject *parent)
    : QAbstractListModel(parent)
    , m_session(session)
    , m_transfers(transfers)
{
    connect(m_transfers, &TransferList::transferEnded, this, [this](bool upload, const QString &remoteDir, const QString &) {
        if (upload && remoteDir == m_path) refresh();
    });
}

QObject *FileBrowser::transfersObject() const
{
    return m_transfers;
}

int FileBrowser::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_visible.size();
}

QVariant FileBrowser::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_visible.size()) return {};
    const Entry &e = m_entries.at(m_visible.at(index.row()));
    switch (role) {
    case NameRole: return e.name;
    case IsDirRole: return e.dir;
    case IsLinkRole: return e.link;
    case SizeTextRole:
        return e.dir ? QString() : QLocale(QLocale::English).formattedDataSize(qint64(e.size), e.size < 1000 * 1000 ? 0 : 1,
                                                                               QLocale::DataSizeSIFormat);
    case ModifiedTextRole: return modifiedText(e.mtime);
    case PermissionsRole: return permissionString(e.permissions, e.dir, e.link);
    case PathRole: return joinPath(m_path, e.name);
    case KindRole: return kindOf(e);
    }
    return {};
}

QHash<int, QByteArray> FileBrowser::roleNames() const
{
    return {{NameRole, "name"}, {IsDirRole, "isDir"}, {IsLinkRole, "isLink"}, {SizeTextRole, "sizeText"},
            {ModifiedTextRole, "modifiedText"}, {PermissionsRole, "permissions"}, {PathRole, "path"}, {KindRole, "kind"}};
}

void FileBrowser::setShowHidden(bool on)
{
    if (on == m_showHidden) return;
    m_showHidden = on;
    rebuildVisible();
    emit showHiddenChanged();
}

void FileBrowser::rebuildVisible()
{
    beginResetModel();
    m_visible.clear();
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_showHidden || !m_entries.at(i).name.startsWith(QLatin1Char('.'))) m_visible.append(i);
    endResetModel();
    emit countChanged();
}

void FileBrowser::setLoading(bool on)
{
    if (on == m_loading) return;
    m_loading = on;
    emit loadingChanged();
}

void FileBrowser::setError(const QString &e)
{
    if (e == m_error) return;
    m_error = e;
    emit errorChanged();
}

void FileBrowser::clearError()
{
    setError({});
}

bool FileBrowser::post(std::function<void(SftpWorker &)> job)
{
    if (!m_connected || !m_session->runSftp(std::move(job))) {
        setError(tr("Not connected."));
        setLoading(false); // or the panel waits for a listing that never comes, and won't list once connected
        return false;
    }
    return true;
}

void FileBrowser::connectionChanged(bool connected)
{
    m_connected = connected;
    if (connected) {
        if (m_hasPendingOpen) {
            m_hasPendingOpen = false;
            clearError();
            open(m_pendingOpen);
        } else if (!m_path.isEmpty()) {
            refresh(); // the panel was in use before a reconnect
        }
    } else {
        ++m_request; // answers from the old connection are void
        setLoading(false);
        m_transfers->failActive(tr("The connection was closed."));
    }
}

// ---- navigation ----

void FileBrowser::open(const QString &path)
{
    if (!m_connected) { // e.g. the panel opened while signing in: list it once connected
        m_pendingOpen = path;
        m_hasPendingOpen = true;
        return;
    }
    const int request = ++m_request;
    setLoading(true);
    const QString wanted = path;
    post([this, request, wanted](SftpWorker &w) {
        QString error, canonical;
        QVector<Entry> entries;
        if (sftp_session s = w.sftp(&error)) {
            const QByteArray target = wanted.isEmpty() ? QByteArrayLiteral(".") : wanted.toUtf8();
            for (int attempt = 0; attempt < 2 && !canonical.startsWith(QLatin1Char('/')); ++attempt) {
                char *c = sftp_canonicalize_path(s, target.constData());
                canonical = QString::fromUtf8(c ? c : "");
                ssh_string_free_char(c);
            }
            if (!canonical.startsWith(QLatin1Char('/'))) {
                error = w.lastError();
                qWarning("sftp: can't resolve \"%s\": %s", qPrintable(wanted), qPrintable(error));
                if (error.isEmpty()) error = tr("Couldn't open %1.").arg(wanted.isEmpty() ? tr("the home folder") : wanted);
                canonical.clear();
            } else if (!listDir(s, canonical, &entries)) {
                error = w.lastError();
                qWarning("sftp: can't list \"%s\": %s", qPrintable(canonical), qPrintable(error));
                if (error.isEmpty()) error = tr("Couldn't open %1.").arg(canonical);
            }
        }
        QMetaObject::invokeMethod(this, [this, request, wanted, canonical, entries, error] {
            if (request != m_request) return;
            if (wanted.isEmpty() && !canonical.isEmpty() && m_home.isEmpty()) m_home = canonical;
            applyListing(canonical, entries, error);
        }, Qt::QueuedConnection);
    });
}

void FileBrowser::applyListing(const QString &path, const QVector<Entry> &entries, const QString &error)
{
    if (!error.isEmpty() || !path.startsWith(QLatin1Char('/'))) {
        setError(error.isEmpty() ? tr("Couldn't open that folder.") : error);
        setLoading(false);
        return;
    }
    setError({});
    m_entries = entries;
    std::sort(m_entries.begin(), m_entries.end(), [](const Entry &a, const Entry &b) {
        if (a.dir != b.dir) return a.dir;
        return QString::localeAwareCompare(a.name.toLower(), b.name.toLower()) < 0;
    });
    const bool moved = path != m_path;
    m_path = path;
    rebuildVisible();
    if (moved) emit pathChanged();
    setLoading(false);
}

void FileBrowser::openChild(const QString &name)
{
    if (!requireFolder()) return;
    open(joinPath(m_path, name));
}

void FileBrowser::up()
{
    if (hasFolder() && m_path != QLatin1String("/")) open(parentOf(m_path));
}

bool FileBrowser::hasFolder() const
{
    return m_path.startsWith(QLatin1Char('/'));
}

bool FileBrowser::requireFolder()
{
    if (hasFolder()) return true;
    setError(tr("Open a folder first."));
    return false;
}

QString FileBrowser::childPath(const QString &name) const
{
    return hasFolder() ? joinPath(m_path, name) : QString();
}

void FileBrowser::copyPath(const QString &name) const
{
    if (!hasFolder()) return;
    QGuiApplication::clipboard()->setText(name.isEmpty() ? m_path : joinPath(m_path, name));
}

void FileBrowser::changeTerminalFolder(const QString &name)
{
    if (!hasFolder()) return;
    QString p = name.isEmpty() ? m_path : joinPath(m_path, name);
    p.replace(QLatin1Char('\''), QLatin1String("'\\''"));
    if (Terminal *t = m_session->terminal())
        t->sendText(QStringLiteral("cd '%1'\r").arg(p));
}

// ---- changes ----

void FileBrowser::makeFolder(const QString &name)
{
    if (!requireFolder()) return;
    const QString target = joinPath(m_path, name.trimmed());
    if (name.trimmed().isEmpty() || name.contains(QLatin1Char('/'))) return;
    post([this, target](SftpWorker &w) {
        QString error;
        if (sftp_session s = w.sftp(&error))
            if (sftp_mkdir(s, target.toUtf8().constData(), 0755) != SSH_OK) error = w.lastError();
        QMetaObject::invokeMethod(this, [this, error] {
            if (!error.isEmpty()) setError(tr("Couldn't create the folder: %1").arg(error));
            refresh();
        }, Qt::QueuedConnection);
    });
}

void FileBrowser::rename(const QString &from, const QString &to)
{
    const QString name = to.trimmed();
    if (name.isEmpty() || name == from || name.contains(QLatin1Char('/')) || !requireFolder()) return;
    const QString a = joinPath(m_path, from), b = joinPath(m_path, name);
    post([this, a, b](SftpWorker &w) {
        QString error;
        if (sftp_session s = w.sftp(&error)) {
            if (sftp_attributes existing = sftp_lstat(s, b.toUtf8().constData())) {
                sftp_attributes_free(existing);
                error = tr("Something with that name already exists.");
            } else if (sftp_rename(s, a.toUtf8().constData(), b.toUtf8().constData()) != SSH_OK) {
                error = w.lastError();
            }
        }
        QMetaObject::invokeMethod(this, [this, error] {
            if (!error.isEmpty()) setError(tr("Couldn't rename: %1").arg(error));
            refresh();
        }, Qt::QueuedConnection);
    });
}

void FileBrowser::remove(const QStringList &names)
{
    if (!requireFolder()) return;
    struct Target { QString path; bool dir; };
    QVector<Target> targets;
    for (const QString &n : names)
        for (const Entry &e : std::as_const(m_entries))
            if (e.name == n) targets.append({joinPath(m_path, n), e.dir && !e.link});
    if (targets.isEmpty()) return;
    setLoading(true);
    post([this, targets](SftpWorker &w) {
        QString error;
        int removed = 0;
        if (sftp_session s = w.sftp(&error)) {
            for (const Target &t : targets) {
                if (!removeRemote(s, t.path, t.dir)) {
                    error = QStringLiteral("%1: %2").arg(QFileInfo(t.path).fileName(), w.lastError());
                    break;
                }
                ++removed;
            }
        }
        QMetaObject::invokeMethod(this, [this, error, removed] {
            if (!error.isEmpty()) setError(tr("Couldn't delete %1").arg(error));
            else emit notice(removed == 1 ? tr("Deleted") : tr("%1 items deleted").arg(removed));
            refresh();
        }, Qt::QueuedConnection);
    });
}

// ---- transfers ----

void FileBrowser::download(const QStringList &names, const QUrl &downloadTo)
{
    if (!requireFolder()) return;
    QString dir = downloadTo.isLocalFile() ? downloadTo.toLocalFile() : QString();
    if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty()) dir = QDir::homePath();
    QSet<QString> taken;
    for (const QString &name : names) {
        auto it = std::find_if(m_entries.cbegin(), m_entries.cend(), [&](const Entry &e) { return e.name == name; });
        if (it == m_entries.cend()) continue;
        const Entry entry = *it;
        const QString remote = joinPath(m_path, name);
        const QString local = uniqueLocalPath(dir, name, taken);
        auto cancel = std::make_shared<std::atomic_bool>(false);
        const quint64 id = m_transfers->add(name, false, local, m_path, cancel);
        if (!entry.dir) m_transfers->setTotal(id, entry.size);
        TransferList *list = m_transfers;
        const bool ok = post([list, id, cancel, entry, remote, local](SftpWorker &w) {
            auto t = std::make_unique<SftpTransfer>();
            t->id = id;
            t->upload = false;
            t->list = list;
            t->cancel = cancel;
            QString error;
            sftp_session s = w.sftp(&error);
            if (s && entry.dir) {
                if (!walkRemote(s, remote, local, &t->items, &t->total, *cancel)) error = w.lastError();
            } else if (s) {
                t->items.append({remote, local, entry.size, entry.mtime, false});
                t->total = entry.size;
            }
            if (!error.isEmpty()) {
                QMetaObject::invokeMethod(list, [list, id, error] {
                    list->finished(id, 0, QStringLiteral("failed"), error);
                }, Qt::QueuedConnection);
                return;
            }
            w.addTransfer(std::move(t));
        });
        if (!ok) m_transfers->finished(id, 0, QStringLiteral("failed"), tr("Not connected."));
    }
}

QStringList FileBrowser::conflicts(const QList<QUrl> &urls) const
{
    QStringList out;
    for (const QUrl &u : urls) {
        const QString name = QFileInfo(u.toLocalFile()).fileName();
        for (const Entry &e : m_entries)
            if (e.name == name) { out << name; break; }
    }
    return out;
}

void FileBrowser::upload(const QList<QUrl> &urls)
{
    if (!requireFolder()) return;
    for (const QUrl &u : urls) {
        if (!u.isLocalFile()) continue;
        const QFileInfo fi(u.toLocalFile());
        if (!fi.exists()) continue;
        const QString remoteTop = joinPath(m_path, fi.fileName());
        auto cancel = std::make_shared<std::atomic_bool>(false);
        const quint64 id = m_transfers->add(fi.fileName(), true, fi.absoluteFilePath(), m_path, cancel);

        QVector<SftpTransfer::Item> items;
        quint64 total = 0;
        if (fi.isDir()) {
            items.append({remoteTop, fi.absoluteFilePath(), 0, 0, true});
            QDirIterator it(fi.absoluteFilePath(), QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                            QDirIterator::Subdirectories);
            const QDir base(fi.absoluteFilePath());
            QVector<SftpTransfer::Item> files;
            while (it.hasNext()) {
                it.next();
                const QFileInfo f = it.fileInfo();
                if (f.isSymLink() && f.isDir()) continue;
                const QString rel = base.relativeFilePath(f.absoluteFilePath());
                const QString remote = joinPath(remoteTop, rel);
                if (f.isDir()) items.append({remote, f.absoluteFilePath(), 0, 0, true});
                else if (f.isFile()) {
                    files.append({remote, f.absoluteFilePath(), quint64(f.size()), f.lastModified().toSecsSinceEpoch(), false});
                    total += quint64(f.size());
                }
            }
            // Folders sort before their contents because QDirIterator visits parents first.
            std::stable_sort(items.begin(), items.end(), [](const auto &a, const auto &b) {
                return a.remote.count(QLatin1Char('/')) < b.remote.count(QLatin1Char('/'));
            });
            items += files;
        } else {
            items.append({remoteTop, fi.absoluteFilePath(), quint64(fi.size()), fi.lastModified().toSecsSinceEpoch(), false});
            total = quint64(fi.size());
        }
        m_transfers->setTotal(id, total);

        TransferList *list = m_transfers;
        const bool ok = post([list, id, cancel, items, total](SftpWorker &w) {
            auto t = std::make_unique<SftpTransfer>();
            t->id = id;
            t->upload = true;
            t->list = list;
            t->cancel = cancel;
            t->items = items;
            t->total = total;
            w.addTransfer(std::move(t));
        });
        if (!ok) m_transfers->finished(id, 0, QStringLiteral("failed"), tr("Not connected."));
    }
}
