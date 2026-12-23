#include "VncRsaAes.h"
#include "core/AbortableSocket.h"

#include <QCryptographicHash>
#include <QStringList>
#include <cstring>
#include <vector>

#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/param_build.h>
#include <openssl/rand.h>
#include <openssl/rsa.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using ssize_t_ = int;
#define closeSock closesocket
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using ssize_t_ = ssize_t;
#define closeSock ::close
#endif

namespace VncRsaAes {

const uint32_t kSecurityTypes[] = {kRA2_256, kRA2, kRA2ne_256, kRA2ne, 0};

namespace {

constexpr int kMinKeyBits = 1024;
constexpr int kMaxKeyBits = 8192;
constexpr int kMaxMessage = 8192; // what we send per encrypted message

template <typename T, void (*F)(T *)>
struct Free { void operator()(T *p) const { F(p); } };
using PKey = std::unique_ptr<EVP_PKEY, Free<EVP_PKEY, EVP_PKEY_free>>;
using PKeyCtx = std::unique_ptr<EVP_PKEY_CTX, Free<EVP_PKEY_CTX, EVP_PKEY_CTX_free>>;
using Bn = std::unique_ptr<BIGNUM, Free<BIGNUM, BN_free>>;

void be32(QByteArray *out, quint32 v)
{
    const char b[4] = {char(v >> 24), char(v >> 16), char(v >> 8), char(v)};
    out->append(b, 4);
}

QByteArray padded(const BIGNUM *n, int size)
{
    QByteArray out(size, '\0');
    if (BN_bn2binpad(n, reinterpret_cast<unsigned char *>(out.data()), size) != size) return {};
    return out;
}

PKey publicKeyFrom(const QByteArray &n, const QByteArray &e)
{
    Bn bn(BN_bin2bn(reinterpret_cast<const unsigned char *>(n.constData()), int(n.size()), nullptr));
    Bn be(BN_bin2bn(reinterpret_cast<const unsigned char *>(e.constData()), int(e.size()), nullptr));
    if (!bn || !be) return {};
    OSSL_PARAM_BLD *bld = OSSL_PARAM_BLD_new();
    if (!bld) return {};
    OSSL_PARAM *params = nullptr;
    if (OSSL_PARAM_BLD_push_BN(bld, OSSL_PKEY_PARAM_RSA_N, bn.get())
        && OSSL_PARAM_BLD_push_BN(bld, OSSL_PKEY_PARAM_RSA_E, be.get()))
        params = OSSL_PARAM_BLD_to_param(bld);
    OSSL_PARAM_BLD_free(bld);
    if (!params) return {};
    EVP_PKEY *key = nullptr;
    PKeyCtx ctx(EVP_PKEY_CTX_new_from_name(nullptr, "RSA", nullptr));
    if (ctx && EVP_PKEY_fromdata_init(ctx.get()) == 1)
        EVP_PKEY_fromdata(ctx.get(), &key, EVP_PKEY_PUBLIC_KEY, params);
    OSSL_PARAM_free(params);
    return PKey(key);
}

QByteArray rsaEncrypt(EVP_PKEY *key, const QByteArray &plain)
{
    PKeyCtx ctx(EVP_PKEY_CTX_new(key, nullptr));
    if (!ctx || EVP_PKEY_encrypt_init(ctx.get()) != 1
        || EVP_PKEY_CTX_set_rsa_padding(ctx.get(), RSA_PKCS1_PADDING) != 1)
        return {};
    size_t len = 0;
    const auto *in = reinterpret_cast<const unsigned char *>(plain.constData());
    if (EVP_PKEY_encrypt(ctx.get(), nullptr, &len, in, size_t(plain.size())) != 1) return {};
    QByteArray out(int(len), '\0');
    if (EVP_PKEY_encrypt(ctx.get(), reinterpret_cast<unsigned char *>(out.data()), &len, in, size_t(plain.size())) != 1)
        return {};
    out.resize(int(len));
    return out;
}

QByteArray rsaDecrypt(EVP_PKEY *key, const QByteArray &cipher)
{
    PKeyCtx ctx(EVP_PKEY_CTX_new(key, nullptr));
    if (!ctx || EVP_PKEY_decrypt_init(ctx.get()) != 1
        || EVP_PKEY_CTX_set_rsa_padding(ctx.get(), RSA_PKCS1_PADDING) != 1)
        return {};
    size_t len = 0;
    const auto *in = reinterpret_cast<const unsigned char *>(cipher.constData());
    if (EVP_PKEY_decrypt(ctx.get(), nullptr, &len, in, size_t(cipher.size())) != 1) return {};
    QByteArray out(int(len), '\0');
    if (EVP_PKEY_decrypt(ctx.get(), reinterpret_cast<unsigned char *>(out.data()), &len, in, size_t(cipher.size())) != 1)
        return {};
    out.resize(int(len));
    return out;
}

bool readExact(rfbClient *c, QByteArray *out, int n)
{
    out->resize(n);
    return n == 0 || ReadFromRFBServer(c, out->data(), unsigned(n));
}

bool writeAll(rfbClient *c, const QByteArray &data)
{
    return WriteToRFBServer(c, data.constData(), unsigned(data.size()));
}

// Reads one encrypted message through libvncclient's buffer and decrypts it.
bool readMessage(rfbClient *c, EaxChannel *in, QByteArray *plain)
{
    char header[2];
    if (!ReadFromRFBServer(c, header, 2)) return false;
    const int length = (uchar(header[0]) << 8) | uchar(header[1]);
    QByteArray rest;
    if (!readExact(c, &rest, length + 16)) return false;
    return in->open(header, rest.constData(), length, rest.constData() + length, plain);
}

// Reads exactly n decrypted bytes, keeping any surplus for the next call.
bool readDecrypted(rfbClient *c, EaxChannel *in, QByteArray *buffer, QByteArray *out, int n)
{
    while (buffer->size() < n) {
        QByteArray plain;
        if (!readMessage(c, in, &plain)) return false;
        buffer->append(plain);
    }
    *out = buffer->left(n);
    buffer->remove(0, n);
    return true;
}

} // namespace

// ---------------------------------------------------------------- AES-EAX

struct EaxChannel::Impl {
    EVP_MAC *mac = nullptr;
    EVP_MAC_CTX *macCtx = nullptr;
    EVP_CIPHER_CTX *ctr = nullptr;
    ~Impl()
    {
        EVP_MAC_CTX_free(macCtx);
        EVP_MAC_free(mac);
        EVP_CIPHER_CTX_free(ctr);
    }
};

EaxChannel::EaxChannel() : d(new Impl) {}
EaxChannel::~EaxChannel()
{
    if (!m_key.isEmpty()) OPENSSL_cleanse(m_key.data(), size_t(m_key.size()));
}

bool EaxChannel::setKey(const QByteArray &key)
{
    if (key.size() != 16 && key.size() != 32) return false;
    m_key = key;
    d->mac = EVP_MAC_fetch(nullptr, "CMAC", nullptr);
    d->macCtx = d->mac ? EVP_MAC_CTX_new(d->mac) : nullptr;
    d->ctr = EVP_CIPHER_CTX_new();
    if (!d->macCtx || !d->ctr) return false;
    char cipherName[16];
    std::strcpy(cipherName, key.size() == 16 ? "AES-128-CBC" : "AES-256-CBC");
    const OSSL_PARAM params[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_CIPHER, cipherName, 0),
        OSSL_PARAM_construct_end(),
    };
    return EVP_MAC_init(d->macCtx, reinterpret_cast<const unsigned char *>(m_key.constData()),
                        size_t(m_key.size()), params) == 1;
}

// OMAC^t(data) = CMAC(key, [15 zero bytes, t] || data)
bool EaxChannel::omac(int t, const QByteArray &data, unsigned char out[16])
{
    unsigned char prefix[16] = {};
    prefix[15] = uchar(t);
    size_t len = 0;
    // A fresh copy of the keyed context for every MAC: re-initialising one
    // with a null key isn't reliable on OpenSSL 3.0.
    EVP_MAC_CTX *ctx = EVP_MAC_CTX_dup(d->macCtx);
    const bool ok = ctx
        && EVP_MAC_update(ctx, prefix, 16) == 1
        && EVP_MAC_update(ctx, reinterpret_cast<const unsigned char *>(data.constData()), size_t(data.size())) == 1
        && EVP_MAC_final(ctx, out, &len, 16) == 1 && len == 16;
    EVP_MAC_CTX_free(ctx);
    return ok;
}

bool EaxChannel::ctr(const unsigned char iv[16], const char *in, int length, char *out)
{
    const EVP_CIPHER *cipher = m_key.size() == 16 ? EVP_aes_128_ctr() : EVP_aes_256_ctr();
    int n = 0, tail = 0;
    return EVP_EncryptInit_ex(d->ctr, cipher, nullptr, reinterpret_cast<const unsigned char *>(m_key.constData()), iv) == 1
        && EVP_EncryptUpdate(d->ctr, reinterpret_cast<unsigned char *>(out), &n,
                             reinterpret_cast<const unsigned char *>(in), length) == 1
        && EVP_EncryptFinal_ex(d->ctr, reinterpret_cast<unsigned char *>(out) + n, &tail) == 1;
}

void EaxChannel::nextNonce()
{
    for (unsigned char &b : m_counter)
        if (++b != 0) break;
}

bool EaxChannel::encrypt(const QByteArray &nonce, const QByteArray &header, const QByteArray &plain,
                         QByteArray *cipher, QByteArray *tag)
{
    unsigned char n[16], h[16], c[16];
    cipher->resize(plain.size());
    if (!omac(0, nonce, n) || !omac(1, header, h)
        || !ctr(n, plain.constData(), int(plain.size()), cipher->data())
        || !omac(2, *cipher, c))
        return false;
    tag->resize(16);
    for (int i = 0; i < 16; ++i) (*tag)[i] = char(n[i] ^ h[i] ^ c[i]);
    return true;
}

QByteArray EaxChannel::seal(const QByteArray &plain)
{
    const int length = int(plain.size());
    QByteArray header(2, '\0');
    header[0] = char(length >> 8);
    header[1] = char(length);
    QByteArray cipher, tag;
    if (!encrypt(QByteArray(reinterpret_cast<const char *>(m_counter), 16), header, plain, &cipher, &tag))
        return {};
    nextNonce();
    return header + cipher + tag;
}

bool EaxChannel::open(const char *header, const char *cipher, int length, const char *tag, QByteArray *plain)
{
    unsigned char n[16], h[16], c[16];
    if (!omac(0, QByteArray(reinterpret_cast<const char *>(m_counter), 16), n)
        || !omac(1, QByteArray(header, 2), h)
        || !omac(2, QByteArray(cipher, length), c))
        return false;
    unsigned char diff = 0;
    for (int i = 0; i < 16; ++i) diff |= uchar(tag[i]) ^ (n[i] ^ h[i] ^ c[i]);
    if (diff) return false;
    plain->resize(length);
    if (!ctr(n, cipher, length, plain->data())) return false;
    nextNonce();
    return true;
}

// ---------------------------------------------------------------- handshake

bool authenticate(rfbClient *client, uint32_t type, const Callbacks &cb, std::unique_ptr<Relay> *relay)
{
    const bool wide = type == kRA2_256 || type == kRA2ne_256;
    const bool encryptAll = type == kRA2 || type == kRA2_256;
    const int randomSize = wide ? 32 : 16;
    const auto fail = [&](const QString &why) { if (cb.error) cb.error(why); return false; };

    // 1. The server's public key: u32 bits, modulus, exponent (both padded to the key size).
    QByteArray buf;
    if (!readExact(client, &buf, 4)) return false;
    const quint32 serverBits = (quint32(uchar(buf[0])) << 24) | (quint32(uchar(buf[1])) << 16)
                               | (quint32(uchar(buf[2])) << 8) | quint32(uchar(buf[3]));
    if (serverBits < quint32(kMinKeyBits) || serverBits > quint32(kMaxKeyBits))
        return fail(QStringLiteral("RSA-AES: the server's key size (%1 bits) isn't supported").arg(serverBits));
    const int keyBytes = int((serverBits + 7) / 8);
    QByteArray serverN, serverE;
    if (!readExact(client, &serverN, keyBytes) || !readExact(client, &serverE, keyBytes)) return false;
    PKey serverKey = publicKeyFrom(serverN, serverE);
    if (!serverKey) return fail(QStringLiteral("RSA-AES: the server's key is invalid"));

    QByteArray keyBlob;
    be32(&keyBlob, serverBits);
    keyBlob += serverN + serverE;
    const QByteArray sha1 = QCryptographicHash::hash(keyBlob, QCryptographicHash::Sha1);
    QStringList parts;
    for (int i = 0; i < 8; ++i) parts << QString::asprintf("%02x", uchar(sha1[i]));
    const QString fingerprint = parts.join(QLatin1Char('-'));
    const QString keyHash = QString::fromLatin1(QCryptographicHash::hash(keyBlob, QCryptographicHash::Sha256).toHex());
    if (!cb.verifyServerKey(fingerprint, keyHash, int(serverBits))) return false;

    // 2. Our own key pair, the same size as the server's.
    PKey clientKey(EVP_PKEY_Q_keygen(nullptr, nullptr, "RSA", size_t(serverBits)));
    if (!clientKey) return fail(QStringLiteral("RSA-AES: couldn't make an encryption key"));
    BIGNUM *n = nullptr, *e = nullptr;
    EVP_PKEY_get_bn_param(clientKey.get(), OSSL_PKEY_PARAM_RSA_N, &n);
    EVP_PKEY_get_bn_param(clientKey.get(), OSSL_PKEY_PARAM_RSA_E, &e);
    Bn ownN(n), ownE(e);
    const QByteArray clientN = ownN ? padded(ownN.get(), keyBytes) : QByteArray();
    const QByteArray clientE = ownE ? padded(ownE.get(), keyBytes) : QByteArray();
    if (clientN.isEmpty() || clientE.isEmpty()) return fail(QStringLiteral("RSA-AES: couldn't read the encryption key"));
    QByteArray out;
    be32(&out, serverBits);
    out += clientN + clientE;

    // 3. Our random value, encrypted with the server's key.
    QByteArray clientRandom(randomSize, '\0');
    if (RAND_bytes(reinterpret_cast<unsigned char *>(clientRandom.data()), randomSize) != 1)
        return fail(QStringLiteral("RSA-AES: no random numbers"));
    const QByteArray encrypted = rsaEncrypt(serverKey.get(), clientRandom);
    if (encrypted.size() != keyBytes) return fail(QStringLiteral("RSA-AES: encryption failed"));
    out.append(char(keyBytes >> 8)).append(char(keyBytes));
    out += encrypted;
    if (!writeAll(client, out)) return false;

    // 4. The server's random value, encrypted with our key.
    if (!readExact(client, &buf, 2)) return false;
    const int size = (uchar(buf[0]) << 8) | uchar(buf[1]);
    if (size != keyBytes) return fail(QStringLiteral("RSA-AES: unexpected reply from the server"));
    QByteArray serverEncrypted;
    if (!readExact(client, &serverEncrypted, size)) return false;
    QByteArray serverRandom = rsaDecrypt(clientKey.get(), serverEncrypted);
    if (serverRandom.size() != randomSize) return fail(QStringLiteral("RSA-AES: couldn't decrypt the server's reply"));

    // 5. Session keys: in = H(client random | server random), out = H(server | client).
    const auto algo = wide ? QCryptographicHash::Sha256 : QCryptographicHash::Sha1;
    auto in = std::make_unique<EaxChannel>();
    auto outCh = std::make_unique<EaxChannel>();
    if (!in->setKey(QCryptographicHash::hash(clientRandom + serverRandom, algo).left(randomSize))
        || !outCh->setKey(QCryptographicHash::hash(serverRandom + clientRandom, algo).left(randomSize)))
        return fail(QStringLiteral("RSA-AES: couldn't set up encryption"));
    OPENSSL_cleanse(clientRandom.data(), size_t(clientRandom.size()));
    OPENSSL_cleanse(serverRandom.data(), size_t(serverRandom.size()));

    // 6. Both sides hash both keys (their own first) to prove nobody swapped them.
    QByteArray clientPart, serverPart;
    be32(&clientPart, serverBits);
    clientPart += clientN + clientE;
    be32(&serverPart, serverBits);
    serverPart += serverN + serverE;
    if (!writeAll(client, outCh->seal(QCryptographicHash::hash(clientPart + serverPart, algo)))) return false;
    QByteArray plainBuffer, serverHash;
    if (!readDecrypted(client, in.get(), &plainBuffer, &serverHash, wide ? 32 : 20))
        return fail(QStringLiteral("RSA-AES: the server's reply couldn't be verified"));
    if (serverHash != QCryptographicHash::hash(serverPart + clientPart, algo))
        return fail(QStringLiteral("RSA-AES: the keys don't match; someone may be intercepting the connection"));

    // 7. What the server wants: 1 = user name and password, 2 = password only.
    QByteArray subtype;
    if (!readDecrypted(client, in.get(), &plainBuffer, &subtype, 1)) return false;
    if (subtype[0] != 1 && subtype[0] != 2) return fail(QStringLiteral("RSA-AES: unknown sign-in request from the server"));
    QByteArray user, password;
    if (!cb.credentials(subtype[0] == 1, &user, &password)) return false;
    if (subtype[0] == 2) user.clear();
    user.truncate(255);
    password.truncate(255);
    QByteArray creds;
    creds.append(char(user.size())).append(user).append(char(password.size())).append(password);
    const QByteArray sealed = outCh->seal(creds);
    OPENSSL_cleanse(creds.data(), size_t(creds.size()));
    OPENSSL_cleanse(password.data(), size_t(password.size()));
    if (!writeAll(client, sealed)) return false;

    if (!encryptAll) return true; // the "ne" types continue unencrypted

    // 8. From here on libvncclient talks to the relay. Hand over what it has
    //    already read from the server, plus anything we decrypted ahead.
    //    The server says nothing more until it has checked our password, so
    //    nothing decrypted can be left over.
    if (!plainBuffer.isEmpty()) return fail(QStringLiteral("RSA-AES: unexpected data from the server"));
    QByteArray pending(client->bufoutptr, int(client->buffered));
    auto r = std::make_unique<Relay>(client->sock, pending, std::move(in), std::move(outCh));
    if (r->clientSocket() == RFB_INVALID_SOCKET)
        return fail(QStringLiteral("RSA-AES: couldn't set up the encrypted connection"));
    // The relay owns the server socket now; libvncclient gets the local end.
    client->buffered = 0;
    client->bufoutptr = client->buf;
    client->sock = r->clientSocket();
    *relay = std::move(r);
    return true;
}

// ---------------------------------------------------------------- relay

namespace {

void setBlocking(rfbSocket s, bool blocking)
{
#ifdef _WIN32
    u_long nb = blocking ? 0 : 1;
    ioctlsocket(s, FIONBIO, &nb);
#else
    const int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, blocking ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK));
#endif
}

} // namespace

bool socketPair(rfbSocket *a, rfbSocket *b)
{
#ifdef _WIN32
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) return false;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int len = sizeof addr;
    SOCKET x = INVALID_SOCKET, y = INVALID_SOCKET;
    if (bind(listener, reinterpret_cast<sockaddr *>(&addr), sizeof addr) == 0
        && getsockname(listener, reinterpret_cast<sockaddr *>(&addr), &len) == 0
        && listen(listener, 1) == 0) {
        x = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (x != INVALID_SOCKET && connect(x, reinterpret_cast<sockaddr *>(&addr), sizeof addr) == 0) {
            sockaddr_in peer{}, mine{};
            int pl = sizeof peer, ml = sizeof mine;
            y = accept(listener, reinterpret_cast<sockaddr *>(&peer), &pl);
            // Only accept our own connection, not another local program's.
            if (y != INVALID_SOCKET && (getsockname(x, reinterpret_cast<sockaddr *>(&mine), &ml) != 0
                                        || mine.sin_port != peer.sin_port)) {
                closesocket(y);
                y = INVALID_SOCKET;
            }
        }
    }
    closesocket(listener);
    if (y == INVALID_SOCKET) {
        if (x != INVALID_SOCKET) closesocket(x);
        return false;
    }
    *a = x;
    *b = y;
    return true;
#else
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0) return false;
    preventSigPipe(fds[0]);
    preventSigPipe(fds[1]);
    *a = fds[0];
    *b = fds[1];
    return true;
#endif
}

namespace {

// Either end may be gone by the time we write: libvncclient closes its end as
// soon as the session ends, often in the middle of a picture.
#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0; // see preventSigPipe()
#endif

void shutdownBoth(rfbSocket s)
{
#ifdef _WIN32
    shutdown(s, SD_BOTH);
#else
    shutdown(s, SHUT_RDWR);
#endif
}

bool sendAll(rfbSocket s, const char *data, int n)
{
    while (n > 0) {
        const ssize_t_ w = send(s, data, n, kSendFlags);
        if (w > 0) { data += w; n -= int(w); continue; }
#ifdef _WIN32
        if (w < 0 && WSAGetLastError() == WSAEWOULDBLOCK) {
#else
        if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
#endif
            fd_set wfds;
            FD_ZERO(&wfds);
            FD_SET(s, &wfds);
            timeval tv{1, 0};
            select(int(s) + 1, nullptr, &wfds, nullptr, &tv);
            continue;
        }
        return false;
    }
    return true;
}

} // namespace

Relay::Relay(rfbSocket server, QByteArray pending, std::unique_ptr<EaxChannel> in, std::unique_ptr<EaxChannel> out)
    : m_server(server), m_pending(std::move(pending)), m_in(std::move(in)), m_out(std::move(out))
{
    if (!socketPair(&m_relayEnd, &m_clientEnd)) {
        // Not started: the server socket stays libvncclient's.
        m_relayEnd = m_clientEnd = m_server = RFB_INVALID_SOCKET;
        return;
    }
    setBlocking(m_clientEnd, false); // libvncclient expects a non-blocking socket
    setBlocking(m_relayEnd, true);
    setBlocking(m_server, false);
    m_thread = std::thread([this] { run(); });
}

Relay::~Relay()
{
    // libvncclient closed its end in rfbClientCleanup, so the relay stops; it
    // may be waiting for the server to take something, so end that too.
    if (m_thread.joinable()) {
        shutdownBoth(m_server);
        m_thread.join();
    }
    if (m_relayEnd != RFB_INVALID_SOCKET) closeSock(m_relayEnd);
    if (m_server != RFB_INVALID_SOCKET) closeSock(m_server);
}

void Relay::run()
{
    QByteArray fromServer = m_pending;
    std::vector<char> buf(64 * 1024);
    bool ok = true;
    while (ok) {
        // Pass on every complete message we have.
        while (fromServer.size() >= 2) {
            const int length = (uchar(fromServer[0]) << 8) | uchar(fromServer[1]);
            if (fromServer.size() < 2 + length + 16) break;
            QByteArray plain;
            if (!m_in->open(fromServer.constData(), fromServer.constData() + 2, length,
                            fromServer.constData() + 2 + length, &plain)
                || !sendAll(m_relayEnd, plain.constData(), int(plain.size()))) {
                ok = false;
                break;
            }
            fromServer.remove(0, 2 + length + 16);
        }
        if (!ok) break;

        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(m_server, &rfds);
        FD_SET(m_relayEnd, &rfds);
        const int maxFd = int(m_server > m_relayEnd ? m_server : m_relayEnd);
        timeval tv{0, 500000};
        const int r = select(maxFd + 1, &rfds, nullptr, nullptr, &tv);
        if (r < 0) {
#ifndef _WIN32
            if (errno == EINTR) continue;
#endif
            break;
        }
        if (FD_ISSET(m_server, &rfds)) {
            const ssize_t_ n = recv(m_server, buf.data(), int(buf.size()), 0);
            if (n > 0) fromServer.append(buf.data(), int(n));
#ifdef _WIN32
            else if (!(n < 0 && WSAGetLastError() == WSAEWOULDBLOCK)) break;
#else
            else if (!(n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))) break;
#endif
        }
        if (FD_ISSET(m_relayEnd, &rfds)) {
            const ssize_t_ n = recv(m_relayEnd, buf.data(), kMaxMessage, 0);
            if (n <= 0) break; // libvncclient closed its end
            const QByteArray sealed = m_out->seal(QByteArray(buf.data(), int(n)));
            if (sealed.isEmpty() || !sendAll(m_server, sealed.constData(), int(sealed.size()))) break;
        }
    }
    // Wake libvncclient up: it sees the connection close.
    shutdownBoth(m_relayEnd);
}

} // namespace VncRsaAes
