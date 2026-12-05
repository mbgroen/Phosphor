#pragma once

#include "Session.h"

#include <QMutex>
#include <QWaitCondition>
#include <atomic>
#include <thread>

#include <functional>

class FileBrowser;
class SftpWorker;
class Terminal;
class TransferList;
struct ssh_session_struct;

// An SSH shell on top of libssh. Like the other sessions, the protocol runs
// on its own thread; the terminal screen (libvterm) lives on the UI thread.
//
// Signs in like OpenSSH: ~/.ssh/config (Host aliases, User, Port,
// IdentityFile, ProxyJump), ssh-agent and the default keys, then password or
// keyboard-interactive. Host keys are checked against ~/.ssh/known_hosts.
class SshSession : public Session
{
    Q_OBJECT
public:
    SshSession(const QVariantMap &connection, const QString &password, QObject *parent = nullptr);
    ~SshSession() override;

    void start() override;
    void stop() override;
    void reconnect() override;
    bool needsUsername() const override { return m_askKind == QLatin1String("password"); }
    QList<int> forwardedPorts() const override { return m_forwardedPorts; }

    void provideCredentials(const QString &username, const QString &password, bool remember) override;
    void cancelCredentials() override;
    void answerCertificate(int decision) override;

    Terminal *terminal() const override { return m_term; }
    QObject *filesObject() const override;
    FileBrowser *files() const { return m_files; }

    // Runs an SFTP job on the SSH thread, between terminal reads. False when
    // not connected.
    bool runSftp(std::function<void(SftpWorker &)> job);
    QImage snapshotImage() override;

    // From the terminal view: the size in character cells.
    void setTerminalSize(int rows, int cols) override;

    // libssh's passphrase callback (protocol thread)
    int askPassphrase(const char *prompt, char *buf, size_t len);

private:
    enum class Result { Done, Failed, Retry };

    void run();
    Result connectOnce(QString *error, QString *outcome);
    bool verifyHostKey(ssh_session_struct *s, QString *error);
    bool authenticate(ssh_session_struct *s, QString *error, QString *outcome, bool *retry);
    bool authKbdint(ssh_session_struct *s, bool *retry, int *rc);
    // Shows the sign-in card and waits. kind: password, passphrase or answer.
    bool ask(const QString &kind, const QString &message, QString *answer, bool *userChanged = nullptr);
    void wake();
    void send(const QByteArray &bytes);

    Terminal *m_term = nullptr;
    TransferList *m_transfers = nullptr;
    FileBrowser *m_files = nullptr;
    QList<std::function<void(SftpWorker &)>> m_sftpJobs; // guarded by m_ioMutex
    std::thread m_thread;
    std::atomic_bool m_stop{false};
    int m_wakeFds[2] = {-1, -1};

    QMutex m_ioMutex;          // guards the two below
    QByteArray m_outgoing;     // keyboard → remote
    QSize m_pendingSize;       // cols × rows, to send as a pty resize
    QSize m_termSize{80, 24};

    // sign-in / host key handshake with the UI thread
    QMutex m_promptMutex;
    QWaitCondition m_promptCond;
    bool m_promptReady = false;
    bool m_promptCancelled = false;
    int m_certDecision = 0;
    QString m_username;        // as configured or typed
    QList<int> m_forwardedPorts; // a tunnel: its local ports, once connected
    QString m_password;        // saved or typed
    QString m_answer;          // passphrase or keyboard-interactive answer
    bool m_passwordRejected = false;
    bool m_wasConnected = false;
};
