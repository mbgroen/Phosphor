#pragma once

#include <QByteArray>
#include <QString>
#include <atomic>

// VeNCrypt with a server certificate (the X509 sign-in methods).
//
// libvncclient only accepts a certificate that a certificate authority on
// this computer vouches for and that's made out to the address you typed.
// Home servers (wayvnc on a Raspberry Pi, TigerVNC, x11vnc) make their own
// certificate, so it never passes. Phosphor does what it does for RSA-AES
// keys and SSH host keys: show the certificate's fingerprint, and once you
// trust it, keep a copy and give libvncclient that copy as the one
// certificate to accept.
namespace VncCertificate {

struct Info
{
    QByteArray pem;       // the server's certificate
    QString name;         // a name it's made out to (DNS name, else common name)
    QString commonName;
    QString issuer;
    QString fingerprint;  // SHA-256, AA:BB:...
    QString keyType;      // "EC, 384 bits", "RSA, 2048 bits"
    QByteArray publicKey; // the server's public key (DER SubjectPublicKeyInfo)
};

// Talks VNC and VeNCrypt over `socket` (connected, non-blocking) up to the
// TLS handshake and reads the server's certificate. Leaves the connection
// unusable; the caller closes it. False with a reason in *error.
bool fetch(qintptr socket, const std::atomic_bool &stop, Info *out, QString *error);

// The same for a port that speaks TLS straight away (SPICE's tls-port).
bool fetchTls(qintptr socket, const std::atomic_bool &stop, Info *out, QString *error);

// Where a trusted certificate is kept, by host:port.
QString fileFor(const QString &hostPort);

#ifdef PHOSPHOR_DISTRO_PACKAGE
// A name the certificate in this PEM file is made out to (DNS name, else IP
// address, else common name), for a libvncclient that checks it with GnuTLS.
QByteArray nameIn(const QString &pemFile);
#endif

} // namespace VncCertificate
