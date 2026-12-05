#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <memory>
#include <vector>

#include <libssh/libssh.h>

#ifdef Q_OS_WIN
#include <winsock2.h>
using PollFd = WSAPOLLFD;
#else
#include <poll.h>
using PollFd = pollfd;
#endif

// Carries local TCP connections over an SSH connection ("connect through"
// a jump host). Each target gets a listener on 127.0.0.1 with a port of its
// own; a connection to it is forwarded to the target as the SSH server sees
// it, so names that only resolve on the far side work too.
//
// A target without a host is a SOCKS5 proxy instead: the client names the
// computer it wants (FreeRDP does, so it still checks the real computer's
// certificate and name).
//
// Runs on the SSH session's thread, which calls step() between polls.
class PortForwarder
{
public:
    struct Target {
        QByteArray host; // empty: SOCKS5
        int port = 0;
    };

    PortForwarder();
    ~PortForwarder();
    PortForwarder(const PortForwarder &) = delete;
    PortForwarder &operator=(const PortForwarder &) = delete;

    // Opens a listener for each target. *ports gets their local ports, in order.
    bool listen(const QList<Target> &targets, QList<int> *ports, QString *error);
    // The sockets to wait on, appended to `fds`.
    void addPollFds(std::vector<PollFd> &fds) const;
    // Accepts new connections and moves data both ways. True when anything
    // moved, so the caller polls again without waiting.
    bool step(ssh_session session);
    void closeAll();

    // A blocking connection to one of our listeners, for libssh's
    // SSH_OPTIONS_FD. -1 on failure.
    static qintptr connectLocal(int port);

private:
    struct Listener {
        qintptr fd = -1;
        Target target;
    };
    struct Conn;

    bool openChannel(ssh_session session, Conn &c, const QByteArray &host, int port);
    bool socksStep(ssh_session session, Conn &c);
    bool pump(Conn &c);

    std::vector<Listener> m_listeners;
    std::vector<std::unique_ptr<Conn>> m_conns;
};
