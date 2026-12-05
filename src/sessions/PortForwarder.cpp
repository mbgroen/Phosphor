#include "PortForwarder.h"

#include <QCoreApplication>

#include <algorithm>

#ifdef Q_OS_WIN
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

#ifdef Q_OS_WIN
using Socket = SOCKET;
constexpr Socket kNoSocket = INVALID_SOCKET;
void closeSocket(qintptr s) { closesocket(Socket(s)); }
bool setNonBlocking(qintptr s) { u_long on = 1; return ioctlsocket(Socket(s), FIONBIO, &on) == 0; }
bool wouldBlock() { return WSAGetLastError() == WSAEWOULDBLOCK; }
#else
using Socket = int;
constexpr Socket kNoSocket = -1;
void closeSocket(qintptr s) { ::close(int(s)); }
bool setNonBlocking(qintptr s)
{
    const int f = fcntl(int(s), F_GETFL);
    return f >= 0 && fcntl(int(s), F_SETFL, f | O_NONBLOCK) == 0;
}
bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
#endif

QString tr(const char *text) { return QCoreApplication::translate("PortForwarder", text); }

void noDelay(qintptr s)
{
    int on = 1;
    setsockopt(Socket(s), IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&on), sizeof on);
#ifdef SO_NOSIGPIPE
    setsockopt(Socket(s), SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
}

// send() without SIGPIPE where the platform has the flag for it.
long sendSome(qintptr s, const char *data, size_t len)
{
#ifdef MSG_NOSIGNAL
    return long(::send(Socket(s), data, len, MSG_NOSIGNAL));
#elif defined(Q_OS_WIN)
    return long(::send(Socket(s), data, int(len), 0));
#else
    return long(::send(Socket(s), data, len, 0));
#endif
}

long recvSome(qintptr s, char *data, size_t len)
{
#ifdef Q_OS_WIN
    return long(::recv(Socket(s), data, int(len), 0));
#else
    return long(::recv(Socket(s), data, len, 0));
#endif
}

constexpr int kBuffer = 32768;

} // namespace

struct PortForwarder::Conn {
    qintptr fd = -1;
    ssh_channel ch = nullptr;
    bool socks = false;
    int socksStage = 0;       // 0: greeting, 1: request, 2: done
    QByteArray socksIn;       // what the client sent during the handshake
    QByteArray toClient;      // from the channel, not yet taken by the socket
    QByteArray toChannel;     // from the socket, not yet taken by the channel
    bool clientEof = false;
    bool eofSent = false;
    bool dead = false;

    ~Conn()
    {
        if (ch) {
            if (ssh_channel_is_open(ch)) ssh_channel_close(ch);
            ssh_channel_free(ch);
        }
        if (fd != -1) closeSocket(fd);
    }
};

PortForwarder::PortForwarder() = default;

PortForwarder::~PortForwarder()
{
    closeAll();
}

void PortForwarder::closeAll()
{
    m_conns.clear();
    for (Listener &l : m_listeners)
        if (l.fd != -1) closeSocket(l.fd);
    m_listeners.clear();
}

bool PortForwarder::listen(const QList<Target> &targets, QList<int> *ports, QString *error)
{
    for (const Target &t : targets) {
        const Socket s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == kNoSocket) {
            *error = tr("Couldn't open a local port for the connection.");
            return false;
        }
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // only this computer can use it
        addr.sin_port = 0;
        socklen_t len = sizeof addr;
        if (::bind(s, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0 || ::listen(s, 8) != 0
            || getsockname(s, reinterpret_cast<sockaddr *>(&addr), &len) != 0 || !setNonBlocking(qintptr(s))) {
            closeSocket(qintptr(s));
            *error = tr("Couldn't open a local port for the connection.");
            return false;
        }
        m_listeners.push_back({qintptr(s), t});
        ports->append(ntohs(addr.sin_port));
    }
    return true;
}

void PortForwarder::addPollFds(std::vector<PollFd> &fds) const
{
    for (const Listener &l : m_listeners) {
        PollFd p{};
        p.fd = Socket(l.fd);
        p.events = POLLIN;
        fds.push_back(p);
    }
    for (const auto &c : m_conns) {
        PollFd p{};
        p.fd = Socket(c->fd);
        // Don't read more from a client while the channel hasn't taken the last lot.
        p.events = short((c->toChannel.isEmpty() && !c->clientEof ? POLLIN : 0) | (c->toClient.isEmpty() ? 0 : POLLOUT));
        if (p.events) fds.push_back(p);
    }
}

qintptr PortForwarder::connectLocal(int port)
{
    const Socket s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kNoSocket) return -1;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(quint16(port));
    if (::connect(s, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0) {
        closeSocket(qintptr(s));
        return -1;
    }
    noDelay(qintptr(s));
    return qintptr(s);
}

bool PortForwarder::openChannel(ssh_session session, Conn &c, const QByteArray &host, int port)
{
    c.ch = ssh_channel_new(session);
    if (!c.ch) return false;
    if (ssh_channel_open_forward(c.ch, host.constData(), port, "127.0.0.1", 0) != SSH_OK) {
        qWarning("ssh: couldn't forward to %s:%d: %s", host.constData(), port, ssh_get_error(session));
        ssh_channel_free(c.ch);
        c.ch = nullptr;
        return false;
    }
    return true;
}

// SOCKS5 without authentication, CONNECT only (RFC 1928).
bool PortForwarder::socksStep(ssh_session session, Conn &c)
{
    char buf[512];
    const long n = recvSome(c.fd, buf, sizeof buf);
    if (n == 0 || (n < 0 && !wouldBlock())) { c.dead = true; return true; }
    if (n < 0) return false;
    c.socksIn.append(buf, int(n));

    if (c.socksStage == 0) {
        if (c.socksIn.size() < 2) return true;
        const int methods = quint8(c.socksIn.at(1));
        if (c.socksIn.at(0) != 5) { c.dead = true; return true; }
        if (c.socksIn.size() < 2 + methods) return true;
        c.socksIn.remove(0, 2 + methods);
        c.toClient.append("\x05\x00", 2); // no authentication
        c.socksStage = 1;
    }
    if (c.socksStage == 1) {
        if (c.socksIn.size() < 5) return true;
        const QByteArray &r = c.socksIn;
        if (r.at(0) != 5 || r.at(1) != 1) { // only CONNECT
            c.toClient.append("\x05\x07\x00\x01\0\0\0\0\0\0", 10);
            c.dead = true;
            return true;
        }
        QByteArray host;
        int at = 4;
        switch (quint8(r.at(3))) {
        case 1: // IPv4
            if (r.size() < 10) return true;
            host = QByteArray::number(quint8(r.at(4))) + '.' + QByteArray::number(quint8(r.at(5))) + '.'
                 + QByteArray::number(quint8(r.at(6))) + '.' + QByteArray::number(quint8(r.at(7)));
            at = 8;
            break;
        case 3: { // a name
            const int len = quint8(r.at(4));
            if (r.size() < 5 + len + 2) return true;
            host = r.mid(5, len);
            at = 5 + len;
            break;
        }
        case 4: { // IPv6
            if (r.size() < 22) return true;
            char text[64] = {};
            inet_ntop(AF_INET6, r.constData() + 4, text, sizeof text);
            host = text;
            at = 20;
            break;
        }
        default:
            c.toClient.append("\x05\x08\x00\x01\0\0\0\0\0\0", 10);
            c.dead = true;
            return true;
        }
        const int port = (quint8(r.at(at)) << 8) | quint8(r.at(at + 1));
        const QByteArray rest = r.mid(at + 2);
        c.socksIn.clear();
        if (!openChannel(session, c, host, port)) {
            c.toClient.append("\x05\x05\x00\x01\0\0\0\0\0\0", 10); // refused
            c.dead = true;
            return true;
        }
        c.toClient.append("\x05\x00\x00\x01\0\0\0\0\0\0", 10);
        c.toChannel = rest;
        c.socksStage = 2;
    }
    return true;
}

bool PortForwarder::pump(Conn &c)
{
    bool moved = false;
    char buf[kBuffer];

    // Socket → channel
    if (c.toChannel.isEmpty() && !c.clientEof) {
        const long n = recvSome(c.fd, buf, sizeof buf);
        if (n > 0) { c.toChannel.append(buf, int(n)); moved = true; }
        else if (n == 0) { c.clientEof = true; moved = true; }
        else if (!wouldBlock()) { c.dead = true; return true; }
    }
    if (!c.toChannel.isEmpty()) {
        const int n = ssh_channel_write(c.ch, c.toChannel.constData(), uint32_t(c.toChannel.size()));
        if (n == SSH_ERROR) { c.dead = true; return true; }
        if (n > 0) { c.toChannel.remove(0, n); moved = true; }
    }
    if (c.clientEof && c.toChannel.isEmpty() && !c.eofSent) {
        ssh_channel_send_eof(c.ch);
        c.eofSent = true;
    }

    // Channel → socket
    if (c.toClient.isEmpty()) {
        const int n = ssh_channel_read_nonblocking(c.ch, buf, sizeof buf, 0);
        if (n > 0) { c.toClient.append(buf, n); moved = true; }
        else if (n == SSH_ERROR) { c.dead = true; return true; }
    }
    if (!c.toClient.isEmpty()) {
        const long n = sendSome(c.fd, c.toClient.constData(), size_t(c.toClient.size()));
        if (n > 0) { c.toClient.remove(0, int(n)); moved = true; }
        else if (n < 0 && !wouldBlock()) { c.dead = true; return true; }
    }
    // The far side is done and everything it sent has been passed on.
    if (c.toClient.isEmpty() && (ssh_channel_is_eof(c.ch) || ssh_channel_is_closed(c.ch))) c.dead = true;
    if (c.clientEof && c.eofSent && ssh_channel_is_closed(c.ch)) c.dead = true;
    return moved;
}

bool PortForwarder::step(ssh_session session)
{
    bool moved = false;
    for (const Listener &l : m_listeners) {
        for (;;) {
            const Socket s = ::accept(Socket(l.fd), nullptr, nullptr);
            if (s == kNoSocket) break;
            auto c = std::make_unique<Conn>();
            c->fd = qintptr(s);
            setNonBlocking(c->fd);
            noDelay(c->fd);
            if (l.target.host.isEmpty()) {
                c->socks = true;
            } else if (!openChannel(session, *c, l.target.host, l.target.port)) {
                continue; // closes the socket: the client sees the refusal
            }
            m_conns.push_back(std::move(c));
            moved = true;
        }
    }
    for (auto &c : m_conns) {
        if (c->socks && c->socksStage < 2) {
            moved |= socksStep(session, *c);
            // Send the handshake answer.
            if (!c->toClient.isEmpty()) {
                const long n = sendSome(c->fd, c->toClient.constData(), size_t(c->toClient.size()));
                if (n > 0) c->toClient.remove(0, int(n));
            }
            continue;
        }
        if (!c->dead) moved |= pump(*c);
    }
    const auto before = m_conns.size();
    m_conns.erase(std::remove_if(m_conns.begin(), m_conns.end(),
                                 [](const std::unique_ptr<Conn> &c) { return c->dead; }),
                  m_conns.end());
    return moved || m_conns.size() != before;
}
