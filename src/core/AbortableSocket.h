#pragma once

#include <QByteArray>
#include <QMutex>
#include <QString>
#include <atomic>

// Writing to a connection the other end has closed raises SIGPIPE on Unix,
// which ends the app on the spot, without a crash report. Call this on a new
// socket to get an ordinary write error instead. It covers macOS, whatever
// library does the writing; Linux has no such socket option, so there main()
// ignores the signal.
void preventSigPipe(qintptr socket);

// A TCP connection that the user can cut short at any moment.
//
// Protocol libraries (libvncclient, libssh) block in their own connect and
// reads and don't look at anything we can signal, so Cancel or closing a
// session could hang for as long as their timeout. Instead the protocol
// thread opens the connection here and hands the socket to the library;
// abort(), from any thread, shuts it down, and whatever the library is
// waiting for returns at once.
class AbortableSocket
{
public:
    static constexpr int kTimeoutMs = 15000;

    // On the protocol thread. Returns the connected socket, or -1 with a
    // reason in *error (empty when `stop` was set).
    qintptr connect(const QByteArray &host, int port, const std::atomic_bool &stop, QString *error,
                    int timeoutMs = kTimeoutMs);
    // From any thread: shut the connection down.
    void abort();
    // On the protocol thread, before the library closes the socket, so
    // abort() never touches a closed (and possibly reused) descriptor.
    void release();
    // On the protocol thread: release() and close a socket we opened but
    // didn't hand to a library.
    void close(qintptr socket);

private:
    QMutex m_mutex;
    qintptr m_socket = -1;
};
