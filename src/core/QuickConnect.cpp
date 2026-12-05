#include "QuickConnect.h"
#include "SerialPorts.h"

#include <QRegularExpression>

namespace {

// "serial", "serial COM3 9600", "/dev/ttyUSB0", "COM3", "cu.usbserial-110 9600".
QVariantMap parseSerial(const QString &text)
{
    QStringList words = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    const bool named = !words.isEmpty() && words.first().compare(QLatin1String("serial"), Qt::CaseInsensitive) == 0;
    if (named) words.removeFirst();
    QString port = words.value(0);
    static const QRegularExpression looksLikePort(
        QStringLiteral("^(/dev/\\S+|COM\\d+|cu\\.(usb|SLAB|wch)\\S*|tty(USB|ACM|AMA|S)\\d+)$"), QRegularExpression::CaseInsensitiveOption);
    if (!named && !looksLikePort.match(port).hasMatch()) return {};
    if (words.size() > 2) return {};
    int baud = 0;
    if (words.size() == 2) {
        bool ok = false;
        baud = words.at(1).toInt(&ok);
        if (!ok || baud <= 0) return {};
    }
    QString usbId, name;
    if (port.isEmpty()) { // just "serial": the first USB adapter
        const QVariantList ports = SerialPorts().list();
        if (ports.isEmpty()) return {};
        const QVariantMap first = ports.first().toMap();
        port = first.value("port").toString();
        usbId = first.value("usbId").toString();
        name = first.value("name").toString();
    }
    if (port.startsWith(QLatin1String("/dev/"))) port = port.mid(5);
    QVariantMap serial{{"usbId", usbId}};
    if (baud > 0) serial["baud"] = baud;
    return {{"name", name.isEmpty() ? port : name}, {"proto", "serial"}, {"host", port}, {"port", 0},
            {"username", QString()}, {"domain", QString()}, {"serial", serial}};
}

} // namespace

QVariantMap QuickConnect::parse(const QString &input) const
{
    QString text = input.trimmed();
    if (text.isEmpty()) return {};
    if (const QVariantMap serial = parseSerial(text); !serial.isEmpty()) return serial;

    QString proto;
    const int scheme = text.indexOf(QStringLiteral("://"));
    if (scheme > 0) {
        proto = text.left(scheme).toLower();
        text = text.mid(scheme + 3);
    } else {
        const int space = text.indexOf(QLatin1Char(' '));
        if (space > 0) {
            const QString word = text.left(space).toLower();
            if (word == QLatin1String("ssh") || word == QLatin1String("vnc") || word == QLatin1String("rdp")
                || word == QLatin1String("spice")) {
                proto = word;
                text = text.mid(space + 1).trimmed();
            }
        }
    }
    if (!proto.isEmpty() && proto != QLatin1String("ssh") && proto != QLatin1String("vnc") && proto != QLatin1String("rdp")
        && proto != QLatin1String("spice"))
        return {};

    while (text.endsWith(QLatin1Char('/'))) text.chop(1);

    QString user;
    const int at = text.lastIndexOf(QLatin1Char('@'));
    if (at >= 0) {
        user = text.left(at);
        text = text.mid(at + 1);
    }

    QString host = text;
    int port = 0;
    if (host.startsWith(QLatin1Char('['))) { // [IPv6]:port
        const int close = host.indexOf(QLatin1Char(']'));
        if (close < 0) return {};
        const QString rest = host.mid(close + 1);
        if (rest.startsWith(QLatin1Char(':'))) port = rest.mid(1).toInt();
        host = host.mid(1, close - 1);
    } else if (host.count(QLatin1Char(':')) == 1) {
        const int colon = host.indexOf(QLatin1Char(':'));
        port = host.mid(colon + 1).toInt();
        host = host.left(colon);
    }
    if (host.isEmpty() || host.contains(QLatin1Char(' '))) return {};

    if (proto.isEmpty()) {
        if (port == 22) proto = QStringLiteral("ssh");
        else if ((port >= 5900 && port <= 5999) || (port > 0 && port < 100)) proto = QStringLiteral("vnc");
        else proto = QStringLiteral("rdp");
    }
    // VNC display numbers: host:1 means port 5901
    if (proto == QLatin1String("vnc") && port > 0 && port < 100) port += 5900;

    QString domain;
    const int slash = user.indexOf(QLatin1Char('\\'));
    if (slash >= 0) {
        domain = user.left(slash);
        user = user.mid(slash + 1);
    }

    return {{"name", host}, {"proto", proto}, {"host", host}, {"port", port},
            {"username", user}, {"domain", domain}};
}
