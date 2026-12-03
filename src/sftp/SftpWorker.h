#pragma once

#include <QFile>
#include <QString>
#include <QStringList>
#include <QVector>
#include <atomic>
#include <deque>
#include <functional>
#include <memory>

#include <libssh/sftp.h>

class TransferList;

// One upload or download: a list of files (and folders to create first),
// moved one after another. Lives on the SSH thread.
struct SftpTransfer
{
    struct Item {
        QString remote;
        QString local;
        quint64 size = 0;
        qint64 mtime = 0; // seconds since the epoch, 0 = unknown
        bool dir = false;
    };

    quint64 id = 0;
    bool upload = false;
    QVector<Item> items;
    quint64 total = 0;
    TransferList *list = nullptr; // owned by the session, outlives the SSH thread
    std::shared_ptr<std::atomic_bool> cancel = std::make_shared<std::atomic_bool>(false);

    // progress
    int index = 0;
    quint64 done = 0;
    qint64 lastReport = 0;
    bool started = false;

    // current file
    sftp_file file = nullptr;
    QFile local;
    std::deque<std::pair<sftp_aio, size_t>> inflight;
    bool eof = false;
    quint64 requested = 0;
    quint64 fileDone = 0;
    QByteArray buffer;
};

// SFTP on the SSH thread, over the session's existing connection. Jobs from
// the UI run between terminal reads; transfers advance a slice at a time so
// typing stays responsive.
class SftpWorker
{
public:
    explicit SftpWorker(ssh_session session);
    ~SftpWorker();

    // Opens the SFTP channel on first use. Null with *error set if the
    // server has no SFTP.
    sftp_session sftp(QString *error);
    QString lastError() const;

    void addTransfer(std::unique_ptr<SftpTransfer> t);
    bool busy() const { return !m_transfers.empty(); }
    // Works on the transfer queue until the deadline (ms since epoch).
    void step(qint64 deadline);
    // Fails everything still queued (on disconnect).
    void abortAll(const QString &reason);

private:
    bool openNext(SftpTransfer &t, QString *error);
    bool pump(SftpTransfer &t, qint64 deadline, QString *error); // true when the current file is complete
    void closeCurrent(SftpTransfer &t, bool keep);
    void report(SftpTransfer &t, bool force);
    void finish(SftpTransfer &t, const QString &state, const QString &error);

    ssh_session m_session;
    sftp_session m_sftp = nullptr;
    QString m_openError;
    std::deque<std::unique_ptr<SftpTransfer>> m_transfers;
    size_t m_readChunk = 64 * 1024;
    size_t m_writeChunk = 64 * 1024;
    static constexpr size_t kWindow = 16; // requests in flight per file
};
