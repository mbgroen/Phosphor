#include "RdpFile.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QRegularExpression>
#include <QStringDecoder>

namespace RdpFile {

QVariantMap read(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.readAll();

    QString text;
    if (raw.startsWith("\xFF\xFE") || raw.startsWith("\xFE\xFF") || (raw.size() > 1 && raw.at(1) == '\0'))
        text = QStringDecoder(QStringDecoder::Utf16)(raw);
    else
        text = QString::fromUtf8(raw);

    QMap<QString, QString> kv;
    for (QString line : text.split(QRegularExpression(QStringLiteral("[\r\n]+")), Qt::SkipEmptyParts)) {
        line = line.trimmed();
        const int a = line.indexOf(QLatin1Char(':'));
        const int b = a >= 0 ? line.indexOf(QLatin1Char(':'), a + 1) : -1;
        if (a < 0 || b < 0) continue;
        kv.insert(line.left(a).toLower(), line.mid(b + 1));
    }

    QString address = kv.value(QStringLiteral("full address"));
    if (address.isEmpty()) return {};

    int port = 0;
    if (address.count(QLatin1Char(':')) == 1) {
        port = address.section(QLatin1Char(':'), 1).toInt();
        address = address.section(QLatin1Char(':'), 0, 0);
    }
    if (kv.contains(QStringLiteral("server port"))) port = kv.value(QStringLiteral("server port")).toInt();

    QString user = kv.value(QStringLiteral("username"));
    QString domain = kv.value(QStringLiteral("domain"));
    if (user.contains(QLatin1Char('\\'))) {
        domain = user.section(QLatin1Char('\\'), 0, 0);
        user = user.section(QLatin1Char('\\'), 1);
    }

    QVariantMap rdp{
        {"gateway", kv.value(QStringLiteral("gatewayhostname"))},
        {"audio", kv.value(QStringLiteral("audiomode"), QStringLiteral("0")) == QLatin1String("0")},
        {"clipboard", kv.value(QStringLiteral("redirectclipboard"), QStringLiteral("1")) != QLatin1String("0")},
        {"printers", kv.value(QStringLiteral("redirectprinters")) == QLatin1String("1")},
    };
    if (kv.value(QStringLiteral("screen mode id")) == QLatin1String("2"))
        rdp["resolution"] = QStringLiteral("fullscreen");
    if (kv.value(QStringLiteral("enablecredsspsupport")) == QLatin1String("0"))
        rdp["security"] = QStringLiteral("tls");

    return {{"name", QFileInfo(path).completeBaseName()}, {"proto", "rdp"}, {"host", address},
            {"port", port == 3389 ? 0 : port}, {"username", user}, {"domain", domain}, {"rdp", rdp}};
}

bool write(const QVariantMap &c, const QString &path)
{
    const QVariantMap rdp = c.value("rdp").toMap();
    const int port = c.value("port").toInt();
    QString user = c.value("username").toString();
    if (!c.value("domain").toString().isEmpty()) user = c.value("domain").toString() + QLatin1Char('\\') + user;

    QStringList lines{
        QStringLiteral("full address:s:%1%2").arg(c.value("host").toString(), port > 0 ? QStringLiteral(":%1").arg(port) : QString()),
        QStringLiteral("username:s:%1").arg(user),
        QStringLiteral("screen mode id:i:%1").arg(rdp.value("resolution") == QLatin1String("fullscreen") ? 2 : 1),
        QStringLiteral("use multimon:i:%1").arg(rdp.value("monitors").toInt() > 1 ? 1 : 0),
        QStringLiteral("redirectclipboard:i:%1").arg(rdp.value("clipboard").toBool() ? 1 : 0),
        QStringLiteral("redirectprinters:i:%1").arg(rdp.value("printers").toBool() ? 1 : 0),
        QStringLiteral("audiomode:i:%1").arg(rdp.value("audio").toBool() ? 0 : 2),
        QStringLiteral("enablecredsspsupport:i:%1").arg(rdp.value("security") == QLatin1String("tls") || rdp.value("security") == QLatin1String("rdp") ? 0 : 1),
        QStringLiteral("dynamic resolution:i:1"),
    };
    if (!rdp.value("gateway").toString().isEmpty()) {
        lines << QStringLiteral("gatewayhostname:s:%1").arg(rdp.value("gateway").toString())
              << QStringLiteral("gatewayusagemethod:i:1");
    }

    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(lines.join(QStringLiteral("\r\n")).toUtf8() + "\r\n");
    return f.commit();
}

} // namespace RdpFile
