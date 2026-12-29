#include "VncCertificate.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QStandardPaths>

#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#endif

namespace VncCertificate {
namespace {

constexpr int kTimeoutMs = 15000;

#ifdef _WIN32
using Socket = SOCKET;
#else
using Socket = int;
#endif

QString tr(const char *text) { return QCoreApplication::translate("VncCertificate", text); }

// Waits until the socket can be read (or written), in short steps so a
// Cancel is noticed. False on timeout, cancel or error.
bool waitFor(Socket s, bool write, const std::atomic_bool &stop, QElapsedTimer &clock)
{
    while (!stop && clock.elapsed() < kTimeoutMs) {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(s, &set);
        timeval tv{0, 200 * 1000};
        const int n = select(int(s) + 1, write ? nullptr : &set, write ? &set : nullptr, nullptr, &tv);
        if (n < 0) return false;
        if (n > 0) return true;
    }
    return false;
}

bool readExact(Socket s, char *buf, int len, const std::atomic_bool &stop, QElapsedTimer &clock)
{
    int got = 0;
    while (got < len) {
        if (!waitFor(s, false, stop, clock)) return false;
        const int n = int(recv(s, buf + got, len - got, 0));
        if (n <= 0) return false;
        got += n;
    }
    return true;
}

bool writeAll(Socket s, const char *buf, int len, const std::atomic_bool &stop, QElapsedTimer &clock)
{
    int sent = 0;
    while (sent < len) {
        if (!waitFor(s, true, stop, clock)) return false;
        const int n = int(send(s, buf + sent, len - sent, 0));
        if (n <= 0) return false;
        sent += n;
    }
    return true;
}

quint32 be32(const unsigned char *p) { return quint32(p[0]) << 24 | quint32(p[1]) << 16 | quint32(p[2]) << 8 | p[3]; }

QString nameEntry(const X509_NAME *name, int nid)
{
    const int i = X509_NAME_get_index_by_NID(name, nid, -1);
    if (i < 0) return {};
    unsigned char *utf8 = nullptr;
    const int n = ASN1_STRING_to_UTF8(&utf8, X509_NAME_ENTRY_get_data(X509_NAME_get_entry(name, i)));
    if (n < 0) return {};
    const QString text = QString::fromUtf8(reinterpret_cast<char *>(utf8), n);
    OPENSSL_free(utf8);
    return text;
}

void describe(X509 *cert, Info *out)
{
    BIO *bio = BIO_new(BIO_s_mem());
    PEM_write_bio_X509(bio, cert);
    char *data = nullptr;
    const long len = BIO_get_mem_data(bio, &data);
    out->pem = QByteArray(data, int(len));
    BIO_free(bio);

    out->commonName = nameEntry(X509_get_subject_name(cert), NID_commonName);
    const QString issuerCn = nameEntry(X509_get_issuer_name(cert), NID_commonName);
    const QString issuerOrg = nameEntry(X509_get_issuer_name(cert), NID_organizationName);
    out->issuer = issuerCn.isEmpty() ? issuerOrg : issuerCn;

    // libvncclient checks the name it was given against the certificate, so
    // remember one the certificate is made out to.
    out->name.clear();
    if (auto *names = static_cast<GENERAL_NAMES *>(X509_get_ext_d2i(cert, NID_subject_alt_name, nullptr, nullptr))) {
        for (int i = 0; i < sk_GENERAL_NAME_num(names) && out->name.isEmpty(); ++i) {
            const GENERAL_NAME *g = sk_GENERAL_NAME_value(names, i);
            if (g->type == GEN_DNS) {
                const ASN1_STRING *s = g->d.dNSName;
                out->name = QString::fromLatin1(reinterpret_cast<const char *>(ASN1_STRING_get0_data(s)), ASN1_STRING_length(s));
            }
        }
        GENERAL_NAMES_free(names);
    }
    if (out->name.isEmpty()) out->name = out->commonName;

    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int mdLen = 0;
    X509_digest(cert, EVP_sha256(), md, &mdLen);
    out->fingerprint = QByteArray(reinterpret_cast<char *>(md), int(mdLen)).toHex(':').toUpper();

    out->publicKey.clear();
    if (EVP_PKEY *key = X509_get0_pubkey(cert)) {
        unsigned char *der = nullptr;
        const int derLen = i2d_PUBKEY(key, &der);
        if (derLen > 0) out->publicKey = QByteArray(reinterpret_cast<char *>(der), derLen);
        OPENSSL_free(der);
        const int bits = EVP_PKEY_get_bits(key);
        const int id = EVP_PKEY_get_base_id(key);
        const QString type = id == EVP_PKEY_RSA ? QStringLiteral("RSA")
            : id == EVP_PKEY_EC                 ? QStringLiteral("EC")
            : id == EVP_PKEY_ED25519            ? QStringLiteral("Ed25519")
                                                : QStringLiteral("Key");
        out->keyType = tr("%1, %2 bits").arg(type).arg(bits);
    }
}

// TLS on `s`, without checking anything: only to see the certificate.
bool readCertificate(Socket s, const std::atomic_bool &stop, QElapsedTimer &clock, Info *out)
{
    SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
    SSL *ssl = ctx ? SSL_new(ctx) : nullptr;
    bool got = false;
    if (ssl) {
        SSL_set_verify(ssl, SSL_VERIFY_NONE, nullptr);
        SSL_set_fd(ssl, int(s));
        for (;;) {
            const int r = SSL_connect(ssl);
            if (r == 1) break;
            const int e = SSL_get_error(ssl, r);
            if ((e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE)
                || !waitFor(s, e == SSL_ERROR_WANT_WRITE, stop, clock))
                break;
        }
        if (X509 *cert = SSL_get1_peer_certificate(ssl)) {
            describe(cert, out);
            X509_free(cert);
            got = true;
        }
        SSL_free(ssl);
    }
    if (ctx) SSL_CTX_free(ctx);
    ERR_clear_error();
    return got;
}

} // namespace

bool fetchTls(qintptr socket, const std::atomic_bool &stop, Info *out, QString *error)
{
    QElapsedTimer clock;
    clock.start();
    if (readCertificate(Socket(socket), stop, clock, out)) return true;
    if (!stop) *error = tr("The server stopped answering while Phosphor read its certificate.");
    return false;
}

bool fetch(qintptr socket, const std::atomic_bool &stop, Info *out, QString *error)
{
    const Socket s = Socket(socket);
    QElapsedTimer clock;
    clock.start();
    auto lost = [&] {
        if (!stop) *error = tr("The server stopped answering while Phosphor read its certificate.");
        return false;
    };

    // VNC: version, then the list of sign-in methods; pick VeNCrypt (19).
    char version[12];
    if (!readExact(s, version, 12, stop, clock)) return lost();
    if (!writeAll(s, "RFB 003.008\n", 12, stop, clock)) return lost();
    unsigned char count = 0;
    if (!readExact(s, reinterpret_cast<char *>(&count), 1, stop, clock)) return lost();
    QByteArray types(count, 0);
    if (count == 0 || !readExact(s, types.data(), count, stop, clock)) return lost();
    if (!types.contains(char(19))) {
        *error = tr("The server doesn't offer VeNCrypt.");
        return false;
    }
    const char vencrypt = 19;
    if (!writeAll(s, &vencrypt, 1, stop, clock)) return lost();

    // VeNCrypt 0.2: version, then its own list; pick one with a certificate.
    unsigned char ver[2];
    if (!readExact(s, reinterpret_cast<char *>(ver), 2, stop, clock)) return lost();
    const char ours[2] = {0, 2};
    if (!writeAll(s, ours, 2, stop, clock)) return lost();
    unsigned char ok = 1;
    if (!readExact(s, reinterpret_cast<char *>(&ok), 1, stop, clock) || ok != 0) return lost();
    unsigned char n = 0;
    if (!readExact(s, reinterpret_cast<char *>(&n), 1, stop, clock)) return lost();
    QByteArray list(n * 4, 0);
    if (n == 0 || !readExact(s, list.data(), n * 4, stop, clock)) return lost();
    quint32 pick = 0;
    for (int i = 0; i < n && !pick; ++i) {
        const quint32 t = be32(reinterpret_cast<const unsigned char *>(list.constData()) + i * 4);
        if (t >= 260 && t <= 263) pick = t; // X509None, X509Vnc, X509Plain, X509SASL
    }
    if (!pick) {
        *error = tr("The server's VeNCrypt doesn't use a certificate.");
        return false;
    }
    const unsigned char choice[4] = {0, 0, quint8(pick >> 8), quint8(pick)};
    if (!writeAll(s, reinterpret_cast<const char *>(choice), 4, stop, clock)) return lost();
    unsigned char accepted = 0;
    if (!readExact(s, reinterpret_cast<char *>(&accepted), 1, stop, clock) || accepted != 1) return lost();

    const bool got = readCertificate(s, stop, clock, out);
    if (!got) return lost();
    return true;
}

QString fileFor(const QString &hostPort)
{
    QString safe = hostPort;
    safe.replace(QLatin1Char(':'), QLatin1Char('_')).replace(QLatin1Char('/'), QLatin1Char('_'));
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/vnc-certificates/") + safe + QStringLiteral(".pem");
}

#ifdef PHOSPHOR_DISTRO_PACKAGE
QByteArray nameIn(const QString &pemFile)
{
    QFile file(pemFile);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QByteArray pem = file.readAll();
    BIO *bio = BIO_new_mem_buf(pem.constData(), int(pem.size()));
    X509 *cert = PEM_read_bio_X509(bio, nullptr, nullptr, nullptr);
    BIO_free(bio);
    if (!cert) return {};
    Info info;
    describe(cert, &info); // name: DNS name, else common name
    QByteArray dns, ip;
    if (auto *names = static_cast<GENERAL_NAMES *>(X509_get_ext_d2i(cert, NID_subject_alt_name, nullptr, nullptr))) {
        for (int i = 0; i < sk_GENERAL_NAME_num(names); ++i) {
            const GENERAL_NAME *g = sk_GENERAL_NAME_value(names, i);
            if (g->type == GEN_DNS && dns.isEmpty()) {
                dns = info.name.toLatin1();
            } else if (g->type == GEN_IPADD && ip.isEmpty()) {
                const QByteArray raw(reinterpret_cast<const char *>(ASN1_STRING_get0_data(g->d.iPAddress)),
                                     ASN1_STRING_length(g->d.iPAddress));
                char text[64] = {};
                if (inet_ntop(raw.size() == 4 ? AF_INET : AF_INET6, raw.constData(), text, sizeof text)) ip = text;
            }
        }
        GENERAL_NAMES_free(names);
    }
    X509_free(cert);
    return !dns.isEmpty() ? dns : !ip.isEmpty() ? ip : info.commonName.toUtf8();
}
#endif

} // namespace VncCertificate
