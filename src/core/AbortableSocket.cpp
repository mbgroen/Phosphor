#include "AbortableSocket.h"

#include <QCoreApplication>
#include <QMutexLocker>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

#ifdef _WIN32
using Socket = SOCKET;
const Socket kInvalid = INVALID_SOCKET;
void closeSocket(Socket s) { closesocket(s); }
bool setNonBlocking(Socket s) { u_long on = 1; return ioctlsocket(s, FIONBIO, &on) == 0; }
bool inProgress() { const int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS; }
void shutdownSocket(Socket s) { shutdown(s, SD_BOTH); }
QString resolveError(int err) { return QString::fromWCharArray(gai_strerrorW(err)); }
#else
using Socket = int;
const Socket kInvalid = -1;
void closeSocket(Socket s) { ::close(s); }
bool setNonBlocking(Socket s) { const int f = fcntl(s, F_GETFL); return f >= 0 && fcntl(s, F_SETFL, f | O_NONBLOCK) == 0; }
bool inProgress() { return errno == EINPROGRESS || errno == EWOULDBLOCK; }
void shutdownSocket(Socket s) { shutdown(s, SHUT_RDWR); }
QString resolveError(int err) { return QString::fromLocal8Bit(gai_strerror(err)); }
#endif

QString tr(const char *text) { return QCoreApplication::translate("AbortableSocket", text); }

} // namespace

void preventSigPipe(qintptr socket)
{
#ifdef SO_NOSIGPIPE
    const int on = 1;
    setsockopt(Socket(socket), SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#else
    Q_UNUSED(socket)
#endif
}

qintptr AbortableSocket::connect(const QByteArray &host, int port, const std::atomic_bool &stop, QString *error,
                                 int timeoutMs)
{
    error->clear();
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo *res = nullptr;
    const QByteArray portText = QByteArray::number(port);
    if (const int err = getaddrinfo(host.isEmpty() ? "localhost" : host.constData(), portText.constData(), &hints, &res)) {
        *error = tr("Couldn't resolve %1 (%2)").arg(QString::fromUtf8(host), resolveError(err));
        return -1;
    }
    Socket result = kInvalid;
    for (addrinfo *a = res; a && !stop && result == kInvalid; a = a->ai_next) {
        const Socket s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == kInvalid) continue;
        preventSigPipe(qintptr(s));
        {
            QMutexLocker lock(&m_mutex);
            m_socket = qintptr(s);
        }
        bool ok = setNonBlocking(s);
        if (ok && ::connect(s, a->ai_addr, int(a->ai_addrlen)) != 0) {
            ok = false;
            if (inProgress()) {
                // Wait in short steps so a Cancel is noticed quickly.
                for (int waited = 0; waited < timeoutMs && !stop; waited += 200) {
                    fd_set wr, ex;
                    FD_ZERO(&wr);
                    FD_ZERO(&ex);
                    FD_SET(s, &wr);
                    FD_SET(s, &ex);
                    timeval tv{0, 200 * 1000};
                    const int n = select(int(s) + 1, nullptr, &wr, &ex, &tv);
                    if (n < 0) break;
                    if (n == 0) continue;
                    int soErr = 0;
                    socklen_t len = sizeof soErr;
                    getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&soErr), &len);
                    ok = soErr == 0 && FD_ISSET(s, &wr);
                    if (!ok) *error = tr("Unable to connect (%1)").arg(qt_error_string(soErr));
                    break;
                }
                if (!ok && error->isEmpty() && !stop) *error = tr("Unable to connect: timed out");
            }
        } else if (!ok) {
            *error = tr("Unable to connect");
        }
        if (ok) {
            int one = 1;
            setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&one), sizeof one);
            result = s;
        } else {
            release();
            closeSocket(s);
        }
    }
    freeaddrinfo(res);
    if (stop) error->clear();
    else if (result == kInvalid && error->isEmpty()) *error = tr("Unable to connect");
    return result == kInvalid ? -1 : qintptr(result);
}

void AbortableSocket::abort()
{
    QMutexLocker lock(&m_mutex);
    if (m_socket != -1) shutdownSocket(Socket(m_socket));
}

void AbortableSocket::release()
{
    QMutexLocker lock(&m_mutex);
    m_socket = -1;
}

void AbortableSocket::close(qintptr socket)
{
    release();
    if (socket != -1) closeSocket(Socket(socket));
}
