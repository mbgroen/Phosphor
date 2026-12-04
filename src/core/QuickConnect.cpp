#include "QuickConnect.h"

QVariantMap QuickConnect::parse(const QString &input) const
{
    QString text = input.trimmed();
    if (text.isEmpty()) return {};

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
