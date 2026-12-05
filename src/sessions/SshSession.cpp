#include "SshSession.h"
#include <QRegularExpression>

#include "PortForwarder.h"
#include "sftp/FileBrowser.h"
#include "sftp/SftpWorker.h"
#include "sftp/TransferList.h"
#include "terminal/Terminal.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QThread>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QMessageAuthenticationCode>
#include <QPainter>
#include <QSaveFile>
#include <QScopeGuard>
#include <QtMath>

#include <libssh/callbacks.h>
#include <libssh/libssh.h>

#ifdef Q_OS_WIN
#include <winsock2.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif

namespace {

QString sshError(ssh_session s)
{
    return QString::fromUtf8(ssh_get_error(s)).trimmed();
}

QString expandHome(QString path)
{
    if (path.startsWith(QLatin1String("~/"))) path = QDir::homePath() + path.mid(1);
    return path;
}

QString knownHostsPath()
{
    return QDir::homePath() + QStringLiteral("/.ssh/known_hosts");
}

// Removes a host's entries from known_hosts (plain and hashed), like
// `ssh-keygen -R`, so a new key can replace the old one.
void forgetKnownHost(const QString &host, int port)
{
    const QString name = port == 22 ? host : QStringLiteral("[%1]:%2").arg(host).arg(port);
    QFile in(knownHostsPath());
    if (!in.open(QIODevice::ReadOnly)) return;
    const QList<QByteArray> lines = in.readAll().split('\n');
    in.close();

    auto matches = [&](const QByteArray &hosts) {
        for (const QByteArray &h : hosts.split(',')) {
            if (h.startsWith("|1|")) {
                const QList<QByteArray> parts = h.split('|'); // "", "1", salt, hash
                if (parts.size() < 4) continue;
                const QByteArray salt = QByteArray::fromBase64(parts.at(2));
                const QByteArray mac = QMessageAuthenticationCode::hash(name.toUtf8(), salt, QCryptographicHash::Sha1);
                if (mac == QByteArray::fromBase64(parts.at(3))) return true;
            } else if (QString::fromUtf8(h).compare(name, Qt::CaseInsensitive) == 0) {
                return true;
            }
        }
        return false;
    };

    QByteArray out;
    bool removed = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QByteArray &line = lines.at(i);
        const QByteArray trimmed = line.trimmed();
        if (!trimmed.isEmpty() && !trimmed.startsWith('#') && !trimmed.startsWith('@')
            && matches(trimmed.left(trimmed.indexOf(' ')))) {
            removed = true;
            continue;
        }
        out += line;
        if (i + 1 < lines.size()) out += '\n';
    }
    if (!removed) return;
    QSaveFile save(knownHostsPath());
    if (save.open(QIODevice::WriteOnly)) {
        save.write(out);
        save.commit();
    }
}

int passphraseCallback(const char *prompt, char *buf, size_t len, int echo, int verify, void *userdata)
{
    Q_UNUSED(echo) Q_UNUSED(verify)
    return static_cast<SshSession *>(userdata)->askPassphrase(prompt, buf, len);
}

} // namespace

SshSession::SshSession(const QVariantMap &connection, const QString &password, QObject *parent)
    : Session(connection, parent)
    , m_term(new Terminal(this))
    , m_username(connection.value("username").toString())
    , m_password(password)
{
    m_transfers = new TransferList(this);
    m_files = new FileBrowser(this, m_transfers, this);
    connect(this, &Session::statusChanged, this, [this] {
        m_files->connectionChanged(m_status == Status::Connected);
    });
    connect(m_term, &Terminal::output, this, &SshSession::send);
    connect(m_term, &Terminal::titleChanged, this, [this] {
        m_serverName = m_term->title();
        emit frameSizeChanged();
    });
#ifndef Q_OS_WIN
    if (pipe(m_wakeFds) == 0) {
        fcntl(m_wakeFds[0], F_SETFL, O_NONBLOCK);
        fcntl(m_wakeFds[1], F_SETFL, O_NONBLOCK);
    }
#endif
}

namespace {
// Waits until the server sends something, at most `ms` milliseconds (or just
// sleeps while libssh hasn't opened the socket yet). Only reading: a
// connected socket can always be written, which would make this spin.
void waitForSocket(ssh_session s, int ms)
{
    const socket_t fd = ssh_get_fd(s);
    if (fd == SSH_INVALID_SOCKET) {
        QThread::msleep(ms);
        return;
    }
#ifdef Q_OS_WIN
    WSAPOLLFD p{fd, POLLRDNORM, 0};
    WSAPoll(&p, 1, ms);
#else
    pollfd p{fd, POLLIN, 0};
    poll(&p, 1, ms);
#endif
}
} // namespace

SshSession::~SshSession()
{
    stop();
    if (m_thread.joinable()) m_thread.join();
#ifndef Q_OS_WIN
    if (m_wakeFds[0] >= 0) { close(m_wakeFds[0]); close(m_wakeFds[1]); }
#endif
}

void SshSession::start()
{
    if (m_thread.joinable()) m_thread.join();
    m_stop = false;
    m_passwordRejected = false;
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptCancelled = false;
        m_promptReady = false;
    }
    {
        QMutexLocker lock(&m_ioMutex);
        m_outgoing.clear();
        m_sftpJobs.clear();
    }
    m_forwardedPorts.clear();
    if (holdForTunnel()) return;
    setStatus(Status::Connecting, tr("Connecting to %1…").arg(host()));
    m_thread = std::thread([this] { run(); });
}

void SshSession::stop()
{
    m_stop = true;
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptCancelled = true;
        m_promptCond.wakeAll();
    }
    wake();
    if (m_status == Status::Connecting || m_status == Status::Authenticating || m_status == Status::Connected)
        setStatus(Status::Closed, {}, m_wasConnected ? QStringLiteral("completed") : QStringLiteral("failed"));
}

void SshSession::reconnect()
{
    stop();
    if (m_thread.joinable()) m_thread.join();
    m_term->feed("\r\n");
    start();
}

void SshSession::wake()
{
#ifndef Q_OS_WIN
    if (m_wakeFds[1] >= 0) {
        const char c = 1;
        (void)!write(m_wakeFds[1], &c, 1);
    }
#endif
}

void SshSession::send(const QByteArray &bytes)
{
    if (m_status != Status::Connected || m_viewOnly) return;
    {
        QMutexLocker lock(&m_ioMutex);
        m_outgoing += bytes;
    }
    wake();
}

QObject *SshSession::filesObject() const
{
    return m_files;
}

bool SshSession::runSftp(std::function<void(SftpWorker &)> job)
{
    if (m_status != Status::Connected) return false;
    {
        QMutexLocker lock(&m_ioMutex);
        m_sftpJobs.append(std::move(job));
    }
    wake();
    return true;
}

void SshSession::setTerminalSize(int rows, int cols)
{
    m_term->resize(rows, cols);
    const QSize size(m_term->cols(), m_term->rows());
    {
        QMutexLocker lock(&m_ioMutex);
        if (size == m_termSize) return;
        m_termSize = size;
        m_pendingSize = size;
    }
    if (m_status == Status::Connected) {
        m_frameSize = size;
        emit frameSizeChanged();
    }
    wake();
}

QImage SshSession::snapshotImage()
{
    if (m_status != Status::Connected) return {};
    return m_term->snapshot();
}

// ---- protocol thread ----

void SshSession::run()
{
    QString error, outcome;
    Result r = Result::Failed;
    for (int attempt = 0; attempt < 4 && !m_stop; ++attempt) {
        error.clear();
        outcome.clear();
        r = connectOnce(&error, &outcome);
        if (r != Result::Retry) break; // Retry: the user typed a different user name
    }
    if (m_stop) return;
    QMetaObject::invokeMethod(this, [this, r, error, outcome] {
        if (m_status == Status::Closed) return;
        if (r == Result::Done)
            setStatus(Status::Closed, error, QStringLiteral("completed"));
        else
            setStatus(Status::Failed, error, outcome.isEmpty() ? QStringLiteral("failed") : outcome);
    }, Qt::QueuedConnection);
}

SshSession::Result SshSession::connectOnce(QString *error, QString *outcome)
{
    ssh_session s = ssh_new();
    if (!s) { *error = tr("Couldn't start SSH."); return Result::Failed; }
    auto cleanup = qScopeGuard([&] { ssh_disconnect(s); ssh_free(s); });

    const QVariantMap opts = m_connection.value("ssh").toMap();
    long timeout = 15;
    ssh_options_set(s, SSH_OPTIONS_TIMEOUT, &timeout);
    ssh_options_set(s, SSH_OPTIONS_HOST, host().toUtf8().constData());
    if (opts.value("sshConfig", true).toBool()) {
        ssh_options_parse_config(s, nullptr);
    } else {
        bool no = false;
        ssh_options_set(s, SSH_OPTIONS_PROCESS_CONFIG, &no);
    }
    // What's set on the connection wins over ~/.ssh/config.
    if (!m_username.isEmpty()) ssh_options_set(s, SSH_OPTIONS_USER, m_username.toUtf8().constData());
    const int port = m_connection.value("port").toInt();
    if (port > 0 && port != 22) ssh_options_set(s, SSH_OPTIONS_PORT, &port);
    const QString identity = expandHome(opts.value("identityFile").toString().trimmed());
    if (!identity.isEmpty()) ssh_options_set(s, SSH_OPTIONS_ADD_IDENTITY, identity.toUtf8().constData());
    if (!opts.value("agent", true).toBool())
        ssh_options_set(s, SSH_OPTIONS_IDENTITY_AGENT, "/nonexistent/phosphor-no-agent");
    QDir().mkpath(QDir::homePath() + QStringLiteral("/.ssh"));
    // Through a jump host: talk SSH over the tunnel's local port. The host
    // and port above stay as they are, so the host key is checked for them.
    if (!m_tunnelPorts.isEmpty()) {
        const qintptr fd = PortForwarder::connectLocal(m_tunnelPorts.first());
        if (fd == -1) {
            *error = tr("Couldn't use the connection through the jump host.");
            *outcome = QStringLiteral("unreachable");
            return Result::Failed;
        }
        socket_t sock = socket_t(fd);
        ssh_options_set(s, SSH_OPTIONS_FD, &sock);
    }

    ssh_callbacks_struct callbacks{};
    callbacks.userdata = this;
    callbacks.auth_function = passphraseCallback;
    ssh_callbacks_init(&callbacks);
    ssh_set_callbacks(s, &callbacks);

    // Connect without blocking, so Cancel (or closing the session) is
    // noticed within a few milliseconds: in blocking mode libssh waits out
    // its whole timeout when a server doesn't answer, and closing the
    // session would wait for that. Works through ProxyJump and ProxyCommand
    // too, which is why libssh opens the connection, not us.
    ssh_set_blocking(s, 0);
    QElapsedTimer waited;
    waited.start();
    int rc;
    while ((rc = ssh_connect(s)) == SSH_AGAIN) {
        if (m_stop) return Result::Failed;
        if (waited.elapsed() > timeout * 1000) {
            *error = tr("Couldn't reach %1: no answer within %2 seconds.").arg(host()).arg(timeout);
            *outcome = QStringLiteral("unreachable");
            return Result::Failed;
        }
        waitForSocket(s, 50);
    }
    ssh_set_blocking(s, 1);
    if (rc != SSH_OK) {
        if (m_stop) return Result::Failed;
        const QString detail = sshError(s);
        *error = throughTunnel() ? unreachableThroughTunnel() : tr("Couldn't reach %1: %2").arg(host(), detail);
        *outcome = QStringLiteral("unreachable");
        return Result::Failed;
    }
    if (!verifyHostKey(s, error)) return Result::Failed;
    {
        // The server's greeting often names the system, e.g.
        // "SSH-2.0-OpenSSH_9.2p1 Raspbian-2+deb12u3" or "..._for_Windows_9.5".
        const QString banner = QString::fromUtf8(ssh_get_serverbanner(s) ? ssh_get_serverbanner(s) : "");
        QString system;
        if (banner.contains(QLatin1String("Raspbian"), Qt::CaseInsensitive)) system = QStringLiteral("raspberryPi");
        else if (banner.contains(QLatin1String("Windows"), Qt::CaseInsensitive)) system = QStringLiteral("windows");
        else if (banner.contains(QRegularExpression(QStringLiteral("Ubuntu|Debian|Fedora|Red ?Hat|CentOS|Alpine|SUSE|Arch"),
                                                    QRegularExpression::CaseInsensitiveOption)))
            system = QStringLiteral("linux");
        QMetaObject::invokeMethod(this, [this, system] { m_detectedSystem = system; }, Qt::QueuedConnection);
    }

    bool retry = false;
    if (!authenticate(s, error, outcome, &retry)) return retry ? Result::Retry : Result::Failed;
    if (m_stop) return Result::Failed;

    // Files only (the Files panel of a VNC session): no shell, just SFTP.
    // A tunnel (to a computer behind this one): no shell, just forwarding.
    const QVariantList forwards = m_connection.value("forward").toList();
    const bool filesOnly = m_connection.value("filesOnly").toBool() || !forwards.isEmpty();
    PortForwarder forwarder;
    QList<int> localPorts;
    if (!forwards.isEmpty()) {
        QList<PortForwarder::Target> targets;
        for (const QVariant &f : forwards) {
            const QVariantMap m = f.toMap();
            targets.append({m.value("host").toString().toUtf8(), m.value("port").toInt()});
        }
        if (!forwarder.listen(targets, &localPorts, error)) return Result::Failed;
    }
    ssh_channel ch = filesOnly ? nullptr : ssh_channel_new(s);
    auto freeChannel = qScopeGuard([&] { if (ch) ssh_channel_free(ch); });
    QSize size;
    {
        QMutexLocker lock(&m_ioMutex);
        size = m_termSize;
        m_pendingSize = QSize();
    }
    if (!filesOnly && (!ch || ssh_channel_open_session(ch) != SSH_OK
        || ssh_channel_request_pty_size(ch, "xterm-256color", size.width(), size.height()) != SSH_OK
        || ssh_channel_request_shell(ch) != SSH_OK)) {
        *error = tr("Signed in, but the server didn't start a shell: %1").arg(sshError(s));
        return Result::Failed;
    }

    char *userName = nullptr;
    ssh_options_get(s, SSH_OPTIONS_USER, &userName);
    const QString user = QString::fromUtf8(userName ? userName : "");
    ssh_string_free_char(userName);

    QMetaObject::invokeMethod(this, [this, user, size, localPorts] {
        m_forwardedPorts = localPorts;
        m_wasConnected = true;
        m_serverName = user.isEmpty() ? QString() : user + QLatin1Char('@') + host();
        m_frameSize = size;
        emit frameSizeChanged();
        setStatus(Status::Connected);
    }, Qt::QueuedConnection);

    // Shell loop: read what the remote side sends, write what the user types.
    // SFTP jobs and transfers run in between, over the same connection.
    SftpWorker sftp(s);
    const socket_t fd = ssh_get_fd(s);
    QByteArray buf(32768, Qt::Uninitialized);
    qint64 lastTraffic = QDateTime::currentMSecsSinceEpoch();
    bool lost = false;
    while (!m_stop) {
        QByteArray incoming;
        for (int stream = 0; ch && stream < 2; ++stream) {
            for (;;) {
                const int n = ssh_channel_read_nonblocking(ch, buf.data(), uint32_t(buf.size()), stream);
                if (n > 0) { incoming.append(buf.constData(), n); continue; }
                if (n == SSH_ERROR) lost = true;
                break;
            }
        }
        if (!incoming.isEmpty()) {
            lastTraffic = QDateTime::currentMSecsSinceEpoch();
            QMetaObject::invokeMethod(this, [this, incoming] { m_term->feed(incoming); }, Qt::QueuedConnection);
        }
        if (lost || (ch && (ssh_channel_is_eof(ch) || ssh_channel_is_closed(ch)))) break;
        if (!ch && !ssh_is_connected(s)) { lost = true; break; }

        QByteArray out;
        QSize resize;
        QList<std::function<void(SftpWorker &)>> jobs;
        {
            QMutexLocker lock(&m_ioMutex);
            out.swap(m_outgoing);
            resize = m_pendingSize;
            m_pendingSize = QSize();
            jobs.swap(m_sftpJobs);
        }
        if (resize.isValid() && ch) ssh_channel_change_pty_size(ch, resize.width(), resize.height());
        for (qsizetype done = 0; ch && done < out.size();) {
            const int n = ssh_channel_write(ch, out.constData() + done, uint32_t(out.size() - done));
            if (n < 0) { lost = true; break; }
            done += n;
        }
        if (lost) break;
        if (!out.isEmpty()) lastTraffic = QDateTime::currentMSecsSinceEpoch();

        for (auto &job : jobs) job(sftp);
        const bool forwarded = forwarder.step(s);
        if (forwarded) lastTraffic = QDateTime::currentMSecsSinceEpoch();
        if (sftp.busy()) {
            // A slice of transfer work, then back to the terminal.
            sftp.step(QDateTime::currentMSecsSinceEpoch() + 25);
            lastTraffic = QDateTime::currentMSecsSinceEpoch();
        }

        // Keep NAT routers from dropping a quiet connection.
        if (QDateTime::currentMSecsSinceEpoch() - lastTraffic > 60000) {
            if (ssh_send_ignore(s, "") != SSH_OK) { lost = true; break; }
            lastTraffic = QDateTime::currentMSecsSinceEpoch();
        }

        const int wait = (sftp.busy() || forwarded) ? 0 : (forwards.isEmpty() ? 1000 : 20);
        std::vector<PollFd> fds;
        fds.push_back({});
        fds.back().fd = fd;
        fds.back().events = POLLIN;
        forwarder.addPollFds(fds);
#ifdef Q_OS_WIN
        WSAPoll(fds.data(), ULONG(fds.size()), qMin(wait, 20));
#else
        if (m_wakeFds[0] >= 0) fds.push_back({m_wakeFds[0], POLLIN, 0});
        poll(fds.data(), nfds_t(fds.size()), wait);
        char drain[64];
        while (m_wakeFds[0] >= 0 && read(m_wakeFds[0], drain, sizeof drain) > 0) {}
#endif
    }

    if (m_stop) return Result::Done;
    if (lost) {
        *error = tr("The connection to %1 was lost: %2").arg(host(), sshError(s));
        *outcome = QStringLiteral("lost");
        return Result::Failed;
    }
    if (!ch) return Result::Done;
    uint32_t code = 0;
    char *signal = nullptr;
    int core = 0;
    ssh_channel_get_exit_state(ch, &code, &signal, &core);
    if (signal) {
        *error = tr("The remote shell ended (signal %1).").arg(QString::fromUtf8(signal));
        ssh_string_free_char(signal);
    } else {
        *error = code ? tr("The remote shell ended with exit code %1.").arg(code)
                      : tr("The remote shell ended.");
    }
    return Result::Done;
}

bool SshSession::verifyHostKey(ssh_session s, QString *error)
{
    ssh_key key = nullptr;
    if (ssh_get_server_publickey(s, &key) != SSH_OK) {
        *error = tr("The server didn't send a host key.");
        return false;
    }
    unsigned char *hash = nullptr;
    size_t hashLen = 0;
    ssh_get_publickey_hash(key, SSH_PUBLICKEY_HASH_SHA256, &hash, &hashLen);
    char *fp = ssh_get_fingerprint_hash(SSH_PUBLICKEY_HASH_SHA256, hash, hashLen);
    const QString fingerprint = QString::fromUtf8(fp ? fp : "");
    const QString keyType = QString::fromUtf8(ssh_key_type_to_char(ssh_key_type(key)));
    ssh_string_free_char(fp);
    ssh_clean_pubkey_hash(&hash);
    ssh_key_free(key);

    const ssh_known_hosts_e state = ssh_session_is_known_server(s);
    if (state == SSH_KNOWN_HOSTS_OK) return true;
    if (state == SSH_KNOWN_HOSTS_ERROR) {
        *error = tr("Couldn't check the host key: %1").arg(sshError(s));
        return false;
    }
    const bool changed = state == SSH_KNOWN_HOSTS_CHANGED || state == SSH_KNOWN_HOSTS_OTHER;

    char *hostName = nullptr;
    ssh_options_get(s, SSH_OPTIONS_HOST, &hostName);
    const QString realHost = QString::fromUtf8(hostName ? hostName : "");
    ssh_string_free_char(hostName);
    unsigned int realPort = 22;
    ssh_options_get_port(s, &realPort);

    const QVariantMap info{
        {"kind", "hostkey"},
        {"host", realHost},
        {"port", realPort},
        {"keyType", keyType},
        {"fingerprint", fingerprint},
        {"changed", changed},
    };
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptReady = false;
        m_promptCancelled = false;
        m_certDecision = 0;
    }
    QMetaObject::invokeMethod(this, [this, info] {
        m_certificate = info;
        m_prompt = QStringLiteral("certificate");
        setStatus(Status::Authenticating, tr("Check the identity of %1").arg(host()));
        emit certificateRequested();
    }, Qt::QueuedConnection);

    int decision = 0;
    {
        QMutexLocker lock(&m_promptMutex);
        while (!m_promptReady && !m_promptCancelled && !m_stop)
            m_promptCond.wait(&m_promptMutex, 200);
        decision = (m_promptReady && !m_promptCancelled) ? m_certDecision : 0;
    }
    if (decision == 0) {
        *error = tr("You chose not to connect.");
        return false;
    }
    if (decision == 1) {
        if (changed) forgetKnownHost(realHost, int(realPort));
        if (ssh_session_update_known_hosts(s) != SSH_OK)
            qWarning("Couldn't save the host key: %s", ssh_get_error(s));
    }
    return true;
}

bool SshSession::authenticate(ssh_session s, QString *error, QString *outcome, bool *retry)
{
    auto signingIn = [this] {
        QMetaObject::invokeMethod(this, [this] {
            if (m_status != Status::Closed) setStatus(Status::Connecting, tr("Signing in…"));
        }, Qt::QueuedConnection);
    };
    signingIn();

    int rc = ssh_userauth_none(s, nullptr);
    if (rc == SSH_AUTH_SUCCESS) return true;
    if (rc == SSH_AUTH_ERROR) { *error = tr("Sign-in failed: %1").arg(sshError(s)); return false; }

    int methods = ssh_userauth_list(s, nullptr);
    if (methods & SSH_AUTH_METHOD_PUBLICKEY) {
        // ssh-agent, the identity files from the connection and ~/.ssh/config,
        // then the default keys; asks for a passphrase only for a key the
        // server would accept.
        rc = ssh_userauth_publickey_auto(s, nullptr, nullptr);
        if (rc == SSH_AUTH_SUCCESS) return true;
        if (rc == SSH_AUTH_ERROR) { *error = tr("Sign-in failed: %1").arg(sshError(s)); return false; }
        methods = ssh_userauth_list(s, nullptr);
    }

    for (int attempt = 0; attempt < 5 && !m_stop; ++attempt) {
        if (methods & SSH_AUTH_METHOD_PASSWORD) {
            if (m_password.isEmpty() || m_passwordRejected) {
                char *u = nullptr;
                ssh_options_get(s, SSH_OPTIONS_USER, &u);
                const QString user = QString::fromUtf8(u ? u : "");
                ssh_string_free_char(u);
                if (m_username.isEmpty()) m_username = user;
                bool userChanged = false;
                QString pw;
                const QString msg = m_passwordRejected ? tr("The password was not accepted.")
                                                       : tr("Password for %1@%2").arg(user, host());
                if (!ask(QStringLiteral("password"), msg, &pw, &userChanged)) {
                    *error = tr("Sign-in was cancelled.");
                    *outcome = QStringLiteral("auth");
                    return false;
                }
                if (userChanged) { *retry = true; return false; }
                m_password = pw;
                signingIn();
            }
            rc = ssh_userauth_password(s, nullptr, m_password.toUtf8().constData());
        } else if (methods & SSH_AUTH_METHOD_INTERACTIVE) {
            if (!authKbdint(s, retry, &rc)) {
                if (*retry) return false;
                *error = tr("Sign-in was cancelled.");
                *outcome = QStringLiteral("auth");
                return false;
            }
        } else {
            *error = (methods & SSH_AUTH_METHOD_PUBLICKEY)
                ? tr("The server only accepts keys, and none of yours was accepted. Add your key to ssh-agent, "
                     "set it under Advanced, or check the server's authorized_keys.")
                : tr("The server doesn't offer a sign-in method Phosphor supports.");
            *outcome = QStringLiteral("auth");
            return false;
        }

        if (rc == SSH_AUTH_SUCCESS) return true;
        if (rc == SSH_AUTH_ERROR) { *error = tr("Sign-in failed: %1").arg(sshError(s)); return false; }
        m_passwordRejected = true;
        m_password.clear();
        methods = ssh_userauth_list(s, nullptr);
    }
    *error = tr("The user name or password was not accepted.");
    *outcome = QStringLiteral("auth");
    return false;
}

bool SshSession::authKbdint(ssh_session s, bool *retry, int *rc)
{
    bool usedSaved = false;
    *rc = ssh_userauth_kbdint(s, nullptr, nullptr);
    while (*rc == SSH_AUTH_INFO && !m_stop) {
        const QString instruction = QString::fromUtf8(ssh_userauth_kbdint_getinstruction(s)).trimmed();
        const int n = ssh_userauth_kbdint_getnprompts(s);
        for (int i = 0; i < n; ++i) {
            char echo = 0;
            const QString prompt = QString::fromUtf8(ssh_userauth_kbdint_getprompt(s, i, &echo)).trimmed();
            QString answer;
            const bool looksLikePassword = !echo && prompt.contains(QLatin1String("assword"));
            if (looksLikePassword && !m_password.isEmpty() && !m_passwordRejected && !usedSaved) {
                answer = m_password;
                usedSaved = true;
            } else {
                const QString kind = looksLikePassword ? QStringLiteral("password") : QStringLiteral("answer");
                QString msg = prompt;
                if (looksLikePassword && m_passwordRejected) msg = tr("The password was not accepted.");
                else if (!instruction.isEmpty()) msg = instruction + QLatin1Char('\n') + prompt;
                bool userChanged = false;
                if (!ask(kind, msg, &answer, &userChanged)) return false;
                if (userChanged) { *retry = true; return false; }
                if (looksLikePassword) { m_password = answer; m_passwordRejected = false; }
            }
            ssh_userauth_kbdint_setanswer(s, unsigned(i), answer.toUtf8().constData());
        }
        *rc = ssh_userauth_kbdint(s, nullptr, nullptr);
    }
    return !m_stop;
}

int SshSession::askPassphrase(const char *prompt, char *buf, size_t len)
{
    Q_UNUSED(prompt)
    QString answer;
    if (!ask(QStringLiteral("passphrase"), tr("This key is protected with a passphrase."), &answer))
        return -1; // skip this key, try the next sign-in method
    const QByteArray utf8 = answer.toUtf8();
    if (size_t(utf8.size()) + 1 > len) return -1;
    memcpy(buf, utf8.constData(), size_t(utf8.size()) + 1);
    return 0;
}

bool SshSession::ask(const QString &kind, const QString &message, QString *answer, bool *userChanged)
{
    const QString userBefore = m_username;
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptReady = false;
        m_promptCancelled = false;
    }
    QMetaObject::invokeMethod(this, [this, kind, message] {
        m_askKind = kind;
        m_prompt = QStringLiteral("credentials");
        setStatus(Status::Authenticating, message);
        emit credentialsRequested();
    }, Qt::QueuedConnection);

    QMutexLocker lock(&m_promptMutex);
    while (!m_promptReady && !m_promptCancelled && !m_stop)
        m_promptCond.wait(&m_promptMutex, 200);
    if (!m_promptReady || m_promptCancelled || m_stop) return false;
    *answer = m_answer;
    if (userChanged) *userChanged = kind == QLatin1String("password") && m_username != userBefore;
    return true;
}

// ---- UI thread: answers from the cards ----

void SshSession::provideCredentials(const QString &username, const QString &password, bool remember)
{
    const QString kind = m_askKind;
    {
        QMutexLocker lock(&m_promptMutex);
        const QString user = username.trimmed();
        if (kind == QLatin1String("password") && !user.isEmpty()) m_username = user;
        m_answer = password;
        if (kind == QLatin1String("password")) m_passwordRejected = false;
        m_promptReady = true;
        m_promptCond.wakeAll();
    }
    setStatus(Status::Connecting, tr("Signing in…"));
    if (remember && kind == QLatin1String("password"))
        emit passwordToRemember(connectionId(), username.trimmed(), password);
}

void SshSession::cancelCredentials()
{
    const bool passphrase = m_askKind == QLatin1String("passphrase");
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptCancelled = true;
        m_promptCond.wakeAll();
    }
    if (passphrase) // skip the key; other sign-in methods may still work
        setStatus(Status::Connecting, tr("Signing in…"));
    else
        stop();
}

void SshSession::answerCertificate(int decision)
{
    {
        QMutexLocker lock(&m_promptMutex);
        m_certDecision = qBound(0, decision, 2);
        m_promptReady = true;
        m_promptCond.wakeAll();
    }
    if (decision == 0) { stop(); return; }
    m_prompt = QStringLiteral("credentials");
    setStatus(Status::Connecting, tr("Signing in…"));
}
