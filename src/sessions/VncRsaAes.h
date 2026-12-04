#pragma once

// RSA-AES sign-in for VNC (security types RA2, RA2ne, RA2_256 and RA2ne_256),
// as used by RealVNC Server, wayvnc (Raspberry Pi OS) and TigerVNC.
//
// The handshake: both sides exchange RSA public keys and RSA-encrypted
// random values, derive two AES keys from them (one per direction), prove
// they saw the same keys with a hash, and the client sends its user name and
// password. Everything after the key exchange is sent as AES-EAX messages:
//   u16 length | ciphertext | 16-byte tag
// with the length as associated data and a per-direction 128-bit little-endian
// message counter as the nonce. The RA2 and RA2_256 types keep encrypting the
// whole session; the "ne" types switch back to plain RFB after sign-in.

#include <QByteArray>
#include <QString>
#include <functional>
#include <memory>
#include <thread>

#include <rfb/rfbclient.h>

namespace VncRsaAes {

constexpr uint32_t kRA2 = 5;
constexpr uint32_t kRA2ne = 6;
constexpr uint32_t kRA2_256 = 129;
constexpr uint32_t kRA2ne_256 = 130;

// The security types this module handles, zero-terminated (for libvncclient).
extern const uint32_t kSecurityTypes[];

// One direction of the encrypted stream.
class EaxChannel
{
public:
    EaxChannel();
    ~EaxChannel();
    EaxChannel(const EaxChannel &) = delete;
    EaxChannel &operator=(const EaxChannel &) = delete;

    bool setKey(const QByteArray &key); // 16 or 32 bytes
    // Encrypts one message (at most 65535 bytes) into length | ciphertext | tag.
    QByteArray seal(const QByteArray &plain);
    // Plain AES-EAX with any nonce and header (seal() uses it; also for tests).
    bool encrypt(const QByteArray &nonce, const QByteArray &header, const QByteArray &plain,
                 QByteArray *cipher, QByteArray *tag);
    // Decrypts one message; header is the 2 length bytes. False if the tag is wrong.
    bool open(const char *header, const char *cipher, int length, const char *tag, QByteArray *plain);

private:
    bool omac(int t, const QByteArray &data, unsigned char out[16]);
    bool ctr(const unsigned char iv[16], const char *in, int length, char *out);
    void nextNonce();

    QByteArray m_key;
    unsigned char m_counter[16] = {};
    struct Impl;
    std::unique_ptr<Impl> d;
};

// Relays the rest of the session between libvncclient and the server,
// decrypting what the server sends and encrypting what libvncclient sends.
// libvncclient talks to one end of a local socket pair instead of the server.
class Relay
{
public:
    Relay(rfbSocket server, QByteArray pending, std::unique_ptr<EaxChannel> in, std::unique_ptr<EaxChannel> out);
    ~Relay(); // waits for the relay thread
    // The socket libvncclient should use from now on, or RFB_INVALID_SOCKET on failure.
    rfbSocket clientSocket() const { return m_clientEnd; }

private:
    void run();

    rfbSocket m_server;
    rfbSocket m_relayEnd = RFB_INVALID_SOCKET;
    rfbSocket m_clientEnd = RFB_INVALID_SOCKET;
    QByteArray m_pending;
    std::unique_ptr<EaxChannel> m_in, m_out;
    std::thread m_thread;
};

// A connected pair of local stream sockets (socketpair() on Unix; a checked
// loopback TCP pair on Windows, which has no socketpair()).
bool socketPair(rfbSocket *a, rfbSocket *b);

struct Callbacks {
    // Asked with the RealVNC-style fingerprint (first 8 bytes of the SHA-1 of
    // the key, as RealVNC Server shows it) and a SHA-256 of the whole key to
    // remember. Return false to stop.
    std::function<bool(const QString &fingerprint, const QString &keyHash, int keyBits)> verifyServerKey;
    // needUser: the server wants a user name too. Return false to cancel.
    std::function<bool(bool needUser, QByteArray *user, QByteArray *password)> credentials;
    std::function<void(const QString &)> error;
};

// Runs the handshake on the client's socket after libvncclient selected one
// of kSecurityTypes. For the fully encrypted types it returns the relay that
// libvncclient must use from then on (already swapped into client->sock).
// Returns false on failure (the reason goes to callbacks.error).
bool authenticate(rfbClient *client, uint32_t type, const Callbacks &callbacks, std::unique_ptr<Relay> *relay);

} // namespace VncRsaAes
