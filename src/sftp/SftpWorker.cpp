#include "SftpWorker.h"

#include "sftp/TransferList.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

#include <fcntl.h>

namespace {

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

QString sftpErrorText(sftp_session sftp, ssh_session s)
{
    switch (sftp ? sftp_get_error(sftp) : 0) {
    case SSH_FX_NO_SUCH_FILE: return QObject::tr("No such file or folder.");
    case SSH_FX_PERMISSION_DENIED: return QObject::tr("Permission denied.");
    case SSH_FX_FILE_ALREADY_EXISTS: return QObject::tr("Something with that name already exists.");
    default: break;
    }
    return QString::fromUtf8(ssh_get_error(s)).trimmed();
}

} // namespace

SftpWorker::SftpWorker(ssh_session session)
    : m_session(session)
{
}

SftpWorker::~SftpWorker()
{
    abortAll(QObject::tr("The connection was closed."));
    if (m_sftp) sftp_free(m_sftp);
}

sftp_session SftpWorker::sftp(QString *error)
{
    if (m_sftp) return m_sftp;
    if (!m_openError.isEmpty()) { if (error) *error = m_openError; return nullptr; }
    sftp_session s = sftp_new(m_session);
    if (!s || sftp_init(s) != SSH_OK) {
        m_openError = QObject::tr("This server doesn't offer file transfer (SFTP): %1")
                          .arg(QString::fromUtf8(ssh_get_error(m_session)).trimmed());
        if (s) sftp_free(s);
        if (error) *error = m_openError;
        return nullptr;
    }
    m_sftp = s;
    if (sftp_limits_t limits = sftp_limits(s)) {
        // Big requests mean fewer round trips; OpenSSH allows 255 KiB.
        m_readChunk = size_t(qBound<quint64>(16 * 1024, limits->max_read_length, 256 * 1024));
        m_writeChunk = size_t(qBound<quint64>(16 * 1024, limits->max_write_length, 256 * 1024));
        sftp_limits_free(limits);
    }
    return m_sftp;
}

QString SftpWorker::lastError() const
{
    return m_sftp ? sftpErrorText(m_sftp, m_session) : m_openError;
}

void SftpWorker::addTransfer(std::unique_ptr<SftpTransfer> t)
{
    m_transfers.push_back(std::move(t));
}

void SftpWorker::abortAll(const QString &reason)
{
    while (!m_transfers.empty()) {
        SftpTransfer &t = *m_transfers.front();
        closeCurrent(t, false);
        finish(t, t.cancel->load() ? QStringLiteral("cancelled") : QStringLiteral("failed"), reason);
        m_transfers.pop_front();
    }
}

void SftpWorker::step(qint64 deadline)
{
    while (!m_transfers.empty() && nowMs() < deadline) {
        SftpTransfer &t = *m_transfers.front();
        auto drop = [&](const QString &state, const QString &error) {
            finish(t, state, error);
            m_transfers.pop_front();
        };
        if (t.cancel->load()) {
            closeCurrent(t, false);
            drop(QStringLiteral("cancelled"), {});
            continue;
        }
        QString error;
        if (!sftp(&error)) { drop(QStringLiteral("failed"), error); continue; }
        if (!t.started) {
            t.started = true;
            report(t, true);
        }
        if (!t.file) {
            if (!openNext(t, &error)) {
                closeCurrent(t, false);
                drop(QStringLiteral("failed"), error);
                continue;
            }
            if (!t.file) { // nothing left
                report(t, true);
                drop(QStringLiteral("done"), {});
                continue;
            }
        }
        const bool complete = pump(t, deadline, &error);
        if (!error.isEmpty()) {
            closeCurrent(t, false);
            drop(QStringLiteral("failed"), error);
            continue;
        }
        if (complete) {
            closeCurrent(t, true);
            ++t.index;
        }
        report(t, false);
    }
}

bool SftpWorker::openNext(SftpTransfer &t, QString *error)
{
    while (t.index < t.items.size()) {
        const SftpTransfer::Item &item = t.items.at(t.index);
        if (!item.remote.startsWith(QLatin1Char('/'))) {
            *error = QObject::tr("Internal error: relative remote path %1.").arg(item.remote);
            return false;
        }
        if (item.dir) {
            if (t.upload) {
                if (sftp_mkdir(m_sftp, item.remote.toUtf8().constData(), 0755) != SSH_OK
                    && sftp_get_error(m_sftp) != SSH_FX_FILE_ALREADY_EXISTS) {
                    // Some servers report "failure" for an existing folder; that's fine.
                    sftp_attributes a = sftp_stat(m_sftp, item.remote.toUtf8().constData());
                    const bool isDir = a && a->type == SSH_FILEXFER_TYPE_DIRECTORY;
                    if (a) sftp_attributes_free(a);
                    if (!isDir) {
                        *error = QObject::tr("Couldn't create the folder %1: %2").arg(item.remote, lastError());
                        return false;
                    }
                }
            } else if (!QDir().mkpath(item.local)) {
                *error = QObject::tr("Couldn't create the folder %1.").arg(item.local);
                return false;
            }
            ++t.index;
            continue;
        }

        t.eof = false;
        t.requested = 0;
        t.fileDone = 0;
        t.local.setFileName(item.local);
        if (t.upload) {
            if (!t.local.open(QIODevice::ReadOnly)) {
                *error = QObject::tr("Couldn't read %1: %2").arg(item.local, t.local.errorString());
                return false;
            }
            const bool exec = QFileInfo(item.local).isExecutable();
            t.file = sftp_open(m_sftp, item.remote.toUtf8().constData(), O_WRONLY | O_CREAT | O_TRUNC,
                               exec ? 0755 : 0644);
            if (!t.file) {
                t.local.close();
                *error = QObject::tr("Couldn't write %1: %2").arg(item.remote, lastError());
                return false;
            }
        } else {
            QDir().mkpath(QFileInfo(item.local).absolutePath());
            if (!t.local.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                *error = QObject::tr("Couldn't save %1: %2").arg(item.local, t.local.errorString());
                return false;
            }
            t.file = sftp_open(m_sftp, item.remote.toUtf8().constData(), O_RDONLY, 0);
            if (!t.file) {
                t.local.close();
                t.local.remove();
                *error = QObject::tr("Couldn't open %1: %2").arg(item.remote, lastError());
                return false;
            }
        }
        return true;
    }
    return true; // all done; t.file stays null
}

bool SftpWorker::pump(SftpTransfer &t, qint64 deadline, QString *error)
{
    const SftpTransfer::Item &item = t.items.at(t.index);
    if (t.upload) {
        if (t.buffer.size() < qsizetype(m_writeChunk)) t.buffer.resize(qsizetype(m_writeChunk));
        do {
            while (!t.eof && t.inflight.size() < kWindow) {
                const qint64 n = t.local.read(t.buffer.data(), qint64(m_writeChunk));
                if (n < 0) { *error = QObject::tr("Couldn't read %1.").arg(item.local); return false; }
                if (n == 0) { t.eof = true; break; }
                sftp_aio aio = nullptr;
                if (sftp_aio_begin_write(t.file, t.buffer.constData(), size_t(n), &aio) == SSH_ERROR) {
                    *error = QObject::tr("Upload failed: %1").arg(lastError());
                    return false;
                }
                t.inflight.emplace_back(aio, size_t(n));
            }
            if (t.inflight.empty()) return t.eof;
            auto [aio, len] = t.inflight.front();
            t.inflight.pop_front();
            if (sftp_aio_wait_write(&aio) == SSH_ERROR) {
                *error = QObject::tr("Upload failed: %1").arg(lastError());
                return false;
            }
            t.fileDone += len;
            t.done += len;
        } while (QDateTime::currentMSecsSinceEpoch() < deadline);
        return false;
    }

    // Download: keep a window of reads in flight; the read past the end returns EOF.
    if (t.buffer.size() < qsizetype(m_readChunk)) t.buffer.resize(qsizetype(m_readChunk));
    do {
        while (!t.eof && t.inflight.size() < kWindow && t.requested <= item.size) {
            sftp_aio aio = nullptr;
            const ssize_t n = sftp_aio_begin_read(t.file, m_readChunk, &aio);
            if (n == SSH_ERROR) { *error = QObject::tr("Download failed: %1").arg(lastError()); return false; }
            t.inflight.emplace_back(aio, size_t(n));
            t.requested += quint64(n);
        }
        if (t.inflight.empty()) {
            if (t.eof) return true;
            t.requested = t.fileDone; // the file grew while we read it: ask for more
            if (item.size < t.fileDone) const_cast<SftpTransfer::Item &>(item).size = t.fileDone;
            continue;
        }
        auto [aio, len] = t.inflight.front();
        t.inflight.pop_front();
        const ssize_t n = sftp_aio_wait_read(&aio, t.buffer.data(), size_t(t.buffer.size()));
        if (n == SSH_ERROR) { *error = QObject::tr("Download failed: %1").arg(lastError()); return false; }
        if (n == 0) { t.eof = true; continue; }
        if (t.local.write(t.buffer.constData(), n) != n) {
            *error = QObject::tr("Couldn't save %1: %2").arg(item.local, t.local.errorString());
            return false;
        }
        t.fileDone += quint64(n);
        t.done += quint64(n);
        if (size_t(n) < len && !t.eof) {
            // A short read: the reads already sent are for the wrong offsets.
            while (!t.inflight.empty()) {
                sftp_aio other = t.inflight.front().first;
                t.inflight.pop_front();
                sftp_aio_wait_read(&other, t.buffer.data(), size_t(t.buffer.size()));
            }
            sftp_seek64(t.file, t.fileDone);
            t.requested = t.fileDone;
        }
    } while (QDateTime::currentMSecsSinceEpoch() < deadline);
    return false;
}

void SftpWorker::closeCurrent(SftpTransfer &t, bool keep)
{
    // Collect answers still on their way so libssh frees them.
    while (!t.inflight.empty()) {
        sftp_aio aio = t.inflight.front().first;
        t.inflight.pop_front();
        if (t.upload) sftp_aio_wait_write(&aio);
        else if (t.buffer.size()) sftp_aio_wait_read(&aio, t.buffer.data(), size_t(t.buffer.size()));
        else sftp_aio_free(aio);
    }
    const bool hadFile = t.file != nullptr;
    const SftpTransfer::Item *item = t.index < t.items.size() ? &t.items.at(t.index) : nullptr;
    if (t.file) {
        sftp_close(t.file);
        t.file = nullptr;
    }
    if (t.local.isOpen()) {
        if (keep && !t.upload && item && item->mtime > 0)
            t.local.setFileTime(QDateTime::fromSecsSinceEpoch(item->mtime), QFileDevice::FileModificationTime);
        t.local.close();
    }
    if (!hadFile || !item) return;
    if (keep) {
        if (t.upload && item->mtime > 0) {
            sftp_attributes_struct a{};
            a.flags = SSH_FILEXFER_ATTR_ACMODTIME;
            a.atime = a.mtime = uint32_t(item->mtime);
            sftp_setstat(m_sftp, item->remote.toUtf8().constData(), &a);
        }
    } else {
        // Don't leave half a file behind.
        if (t.upload) sftp_unlink(m_sftp, item->remote.toUtf8().constData());
        else QFile::remove(item->local);
    }
}

void SftpWorker::report(SftpTransfer &t, bool force)
{
    const qint64 now = nowMs();
    if (!force && now - t.lastReport < 150) return;
    t.lastReport = now;
    if (!t.list) return;
    const quint64 id = t.id, done = t.done, total = t.total;
    const int fileIndex = t.index;
    TransferList *list = t.list;
    QMetaObject::invokeMethod(list, [list, id, done, total, fileIndex] {
        list->progress(id, done, total, fileIndex);
    }, Qt::QueuedConnection);
}

void SftpWorker::finish(SftpTransfer &t, const QString &state, const QString &error)
{
    if (!t.list) return;
    const quint64 id = t.id, done = t.done;
    TransferList *list = t.list;
    QMetaObject::invokeMethod(list, [list, id, done, state, error] {
        list->finished(id, done, state, error);
    }, Qt::QueuedConnection);
}
