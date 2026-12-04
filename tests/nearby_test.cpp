// Checks the mDNS message code, then lists what's on the local network.
//
//   phosphor-nearby-test            parse checks, then a 5-second search
//   phosphor-nearby-test --offline  parse checks only
//
// Prints "parse ok", then one line per computer found:
//   <name>  <host>  <address>  <system>  vnc:5900 ssh:22 ...

#include "core/NetworkBrowser.h"

#include <QCoreApplication>
#include <QTimer>
#include <QtEndian>
#include <cstdio>

namespace {

int failures = 0;
void check(bool ok, const char *what)
{
    if (!ok) { fprintf(stderr, "FAIL %s\n", what); ++failures; }
}

// A hand-built answer, as a Mac sends it: PTR, SRV, TXT and A, with name
// compression pointing back into earlier names.
QByteArray sampleAnswer()
{
    QByteArray m(12, '\0');
    qToBigEndian<quint16>(0x8400, m.data() + 2); // response, authoritative
    qToBigEndian<quint16>(1, m.data() + 6);      // 1 answer
    qToBigEndian<quint16>(3, m.data() + 10);     // 3 additional
    auto label = [&](const QByteArray &l) { m.append(char(l.size())); m.append(l); };
    auto u16 = [&](quint16 v) { char b[2]; qToBigEndian(v, b); m.append(b, 2); };
    auto u32 = [&](quint32 v) { char b[4]; qToBigEndian(v, b); m.append(b, 4); };

    // PTR _rfb._tcp.local -> Studio Mac._rfb._tcp.local
    const int typeAt = m.size();
    label("_rfb"); label("_tcp"); label("local"); m.append('\0');
    u16(12); u16(1); u32(4500);
    const int lenAt = m.size(); u16(0);
    const int instanceAt = m.size();
    label("Studio Mac"); u16(0xC000 | typeAt);
    qToBigEndian<quint16>(quint16(m.size() - lenAt - 2), m.data() + lenAt);

    // SRV Studio Mac._rfb._tcp.local -> Studio-Mac.local:5900
    u16(0xC000 | instanceAt); u16(33); u16(0x8001); u32(120);
    const int srvLenAt = m.size(); u16(0);
    u16(0); u16(0); u16(5900);
    const int hostAt = m.size();
    label("Studio-Mac"); u16(0xC000 | (typeAt + 10)); // "local"
    qToBigEndian<quint16>(quint16(m.size() - srvLenAt - 2), m.data() + srvLenAt);

    // TXT Studio Mac._device-info._tcp.local: model=Mac14,2
    label("Studio Mac"); label("_device-info"); label("_tcp"); u16(0xC000 | (typeAt + 10));
    u16(16); u16(1); u32(4500);
    const QByteArray txt = "model=Mac14,2";
    u16(quint16(txt.size() + 1)); m.append(char(txt.size())); m.append(txt);

    // A Studio-Mac.local -> 192.168.1.20
    u16(0xC000 | hostAt); u16(1); u16(0x8001); u32(120);
    u16(4); u32(0xC0A80114);
    return m;
}

void parseChecks()
{
    const QByteArray q = NetworkBrowser::buildQuery({{"_rfb._tcp.local", 12}});
    check(q.size() == 12 + 17 + 4, "query size");
    check(q.mid(12, 5) == QByteArray("\x04_rfb", 5), "query first label");

    const auto records = NetworkBrowser::parseMessage(sampleAnswer());
    check(records.size() == 4, "four records");
    if (records.size() == 4) {
        check(records[0].type == 12 && records[0].target == "Studio Mac._rfb._tcp.local", "PTR target");
        check(records[1].type == 33 && records[1].port == 5900 && records[1].target == "Studio-Mac.local", "SRV");
        check(records[2].type == 16 && records[2].txt.value(0) == "model=Mac14,2", "TXT");
        check(records[3].type == 1 && records[3].address.toString() == QLatin1String("192.168.1.20"), "A");
    }
    // Truncated and garbage input must not crash.
    const QByteArray full = sampleAnswer();
    for (int n = 0; n < full.size(); ++n) NetworkBrowser::parseMessage(full.left(n));
    QByteArray loop(14, '\0');
    loop[5] = 1; loop[12] = char(0xC0); loop[13] = 12; // a name pointing at itself
    NetworkBrowser::parseMessage(loop);

    check(NetworkBrowser::guessSystem(QStringLiteral("MacBookPro18,3"), {}, {}) == QLatin1String("macOS"), "Mac model");
    check(NetworkBrowser::guessSystem(QStringLiteral("Mac14,2"), {}, {}) == QLatin1String("macOS"), "Mac Studio model");
    check(NetworkBrowser::guessSystem(QStringLiteral("Xserve"), {}, {}) == QLatin1String("unknown"), "NAS posing as Xserve");
    check(NetworkBrowser::guessSystem({}, QStringLiteral("raspberrypi.local"), {}) == QLatin1String("raspberryPi"), "Pi host");
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    parseChecks();
    if (failures) return 1;
    printf("parse ok\n");
    if (app.arguments().contains(QStringLiteral("--offline"))) return 0;

    NetworkBrowser browser;
    browser.setActive(true);
    QTimer::singleShot(5000, &app, [&] {
        for (int i = 0; i < browser.rowCount(); ++i) {
            const QModelIndex ix = browser.index(i);
            QStringList services;
            for (const QVariant &v : ix.data(NetworkBrowser::ServicesRole).toList())
                services << v.toMap().value("proto").toString() + ':' + v.toMap().value("port").toString();
            printf("%s  %s  %s  %s  %s\n", qPrintable(ix.data(NetworkBrowser::NameRole).toString()),
                   qPrintable(ix.data(NetworkBrowser::HostRole).toString()),
                   qPrintable(ix.data(NetworkBrowser::AddressRole).toString()),
                   qPrintable(ix.data(NetworkBrowser::SystemRole).toString()), qPrintable(services.join(' ')));
        }
        printf("found %d\n", browser.rowCount());
        app.quit();
    });
    return app.exec();
}
