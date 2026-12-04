// RSA-AES building blocks, without a server:
//  - AES-EAX against the test vectors from Bellare, Rogaway, Wagner,
//    "The EAX Mode of Operation", plus tampering and counter checks;
//  - the relay between libvncclient and the server, both directions,
//    over the same socket pair the app uses (loopback TCP on Windows).
//
//   cmake --build build --target phosphor-eax-test && build/phosphor-eax-test
#include "sessions/VncRsaAes.h"
#include <chrono>
#include <cstdio>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#define closeSock closesocket
#else
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#define closeSock ::close
#endif

// Reads until `want` bytes arrived or 5 seconds passed (the socket may be non-blocking).
static QByteArray readFor(rfbSocket s, int want)
{
    QByteArray got;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (got.size() < want && std::chrono::steady_clock::now() < deadline) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(s, &fds);
        timeval tv{0, 100000};
        if (select(int(s) + 1, &fds, nullptr, nullptr, &tv) <= 0) continue;
        char buf[4096];
        const int n = int(recv(s, buf, int(sizeof buf), 0));
        if (n <= 0) break;
        got.append(buf, n);
    }
    return got;
}

// Sends everything, waiting while the socket is full (it may be non-blocking).
static void sendFully(rfbSocket s, QByteArray data)
{
    int off = 0;
    while (off < data.size()) {
        const int n = int(send(s, data.constData() + off, int(data.size()) - off, 0));
        if (n > 0) { off += n; continue; }
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(s, &fds);
        timeval tv{0, 100000};
        select(int(s) + 1, nullptr, &fds, nullptr, &tv);
    }
}

static int relayTest()
{
    int failed = 0;
    rfbSocket server = RFB_INVALID_SOCKET, relayServerEnd = RFB_INVALID_SOCKET;
    if (!VncRsaAes::socketPair(&server, &relayServerEnd)) { printf("FAIL socket pair\n"); return 1; }
    const QByteArray k1(16, 'a'), k2(16, 'b');
    VncRsaAes::EaxChannel serverOut, serverIn; // the server's side: sends with k1, reads with k2
    serverOut.setKey(k1);
    serverIn.setKey(k2);
    auto in = std::make_unique<VncRsaAes::EaxChannel>();
    auto out = std::make_unique<VncRsaAes::EaxChannel>();
    in->setKey(k1);
    out->setKey(k2);

    // Part of the first message already read by libvncclient before the hand-over.
    const QByteArray first = serverOut.seal("ServerInit, already buffered");
    const QByteArray pending = first.left(10);
    VncRsaAes::Relay relay(relayServerEnd, pending, std::move(in), std::move(out));
    const rfbSocket client = relay.clientSocket();
    if (client == RFB_INVALID_SOCKET) { printf("FAIL relay start\n"); closeSock(server); return 1; }
    QByteArray big(100000, 'x');
    for (int i = 0; i < big.size(); ++i) big[i] = char('a' + i % 26);
    QByteArray fromServer = first.mid(10);
    for (int off = 0; off < big.size(); off += 30000) fromServer += serverOut.seal(big.mid(off, 30000));
    // Send and read at the same time, like a real server and libvncclient.
    std::thread sender(sendFully, server, fromServer);
    const QByteArray expect = QByteArray("ServerInit, already buffered") + big;
    const QByteArray got = readFor(client, int(expect.size()));
    sender.join();
    printf("%s server -> client through the relay (%d bytes, incl. pending)\n", got == expect ? "PASS" : "FAIL", int(got.size()));
    failed += got != expect;

    // The other way: what libvncclient writes reaches the server encrypted.
    QByteArray up(50000, 'y');
    for (int i = 0; i < up.size(); ++i) up[i] = char('A' + i % 26);
    std::thread upSender(sendFully, client, up);
    QByteArray wire, plainUp;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (plainUp.size() < up.size() && std::chrono::steady_clock::now() < deadline) {
        wire += readFor(server, 1);
        while (wire.size() >= 2) {
            const int len = (uchar(wire[0]) << 8) | uchar(wire[1]);
            if (wire.size() < 2 + len + 16) break;
            QByteArray p;
            if (!serverIn.open(wire.constData(), wire.constData() + 2, len, wire.constData() + 2 + len, &p)) {
                printf("FAIL client -> server message didn't verify\n");
                wire.clear();
                break;
            }
            plainUp += p;
            wire.remove(0, 2 + len + 16);
        }
    }
    upSender.join();
    printf("%s client -> server through the relay (%d bytes)\n", plainUp == up ? "PASS" : "FAIL", int(plainUp.size()));
    failed += plainUp != up;

    // libvncclient hanging up stops the relay (the destructor waits for it).
    closeSock(client);
    closeSock(server);
    return failed;
}
struct V { const char *key, *nonce, *header, *msg, *ct; };
int main()
{
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    const V v[] = {
        {"233952DEE4D5ED5F9B9C6D6FF80FF478", "62EC67F9C3A4A407FCB2A8C49031A8B3", "6BFB914FD07EAE6B", "", "E037830E8389F27B025A2D6527E79D01"},
        {"91945D3F4DCBEE0BF45EF52255F095A4", "BECAF043B0A23D843194BA972C66DEBD", "FA3BFD4806EB53FA", "F7FB", "19DD5C4C9331049D0BDAB0277408F67967E5"},
        {"01F74AD64077F2E704C0F60ADA3DD523", "70C3DB4F0D26368400A10ED05D2BFF5E", "234A3463C1264AC6", "1A47CB4933", "D851D5BAE03A59F238A23E39199DC9266626C40F80"},
        {"D07CF6CBB7F313BDDE66B727AFD3C5E8", "8408DFFF3C1A2B1292DC199E46B7D617", "33CCE2EABFF5A79D", "481C9E39B1", "632A9D131AD4C168A4225D8E1FF755939974A7BEDE"},
        {"8395FCF1E95BEBD697BD010BC766AAC3", "22E7ADD93CFC6393C57EC0B3C17D6B44", "126735FCC320D25A", "CA40D7446E545FFAED3BD12A740A659FFBBB3CEAB7", "CB8920F87A6C75CFF39627B56E3ED197C552D295A7CFC46AFC253B4652B1AF3795B124AB6E"},
    };
    int failed = 0;
    for (const V &t : v) {
        VncRsaAes::EaxChannel ch;
        ch.setKey(QByteArray::fromHex(t.key));
        QByteArray cipher, tag;
        ch.encrypt(QByteArray::fromHex(t.nonce), QByteArray::fromHex(t.header), QByteArray::fromHex(t.msg), &cipher, &tag);
        const bool ok = (cipher + tag).toHex().toUpper() == QByteArray(t.ct);
        printf("%s %s\n", ok ? "PASS" : "FAIL", t.ct);
        failed += !ok;
    }
    // A sealed message must open again, and a changed byte must be refused.
    VncRsaAes::EaxChannel a, b;
    a.setKey(QByteArray(32, 'k')); b.setKey(QByteArray(32, 'k'));
    for (int round = 0; round < 300; ++round) { // past the first counter byte
        const QByteArray msg = QByteArray::number(round).repeated(round % 50 + 1);
        const QByteArray s = a.seal(msg);
        QByteArray plain;
        QByteArray bad = s; if (round == 7) bad[2] = char(bad[2] ^ 1);
        const bool opened = b.open(bad.constData(), bad.constData() + 2, int(bad.size()) - 18, bad.constData() + bad.size() - 16, &plain);
        if (round == 7) { printf("%s tampered message refused\n", opened ? "FAIL" : "PASS"); failed += opened;
            b.open(s.constData(), s.constData() + 2, int(s.size()) - 18, s.constData() + s.size() - 16, &plain); continue; }
        if (!opened || plain != msg) { printf("FAIL round trip %d\n", round); failed++; break; }
    }
    printf("%s 300 sealed messages round trip\n", failed ? "?" : "PASS");
    failed += relayTest();
    printf("%s\n", failed ? "SOME TESTS FAILED" : "all passed");
    return failed;
}
