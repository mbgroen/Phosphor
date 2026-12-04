#include "VvFile.h"

#include <QCoreApplication>
#include <QFile>
#include <QUuid>

namespace VvFile {
namespace {

QString tr(const char *text) { return QCoreApplication::translate("VvFile", text); }

// Values may hold "\n" for line breaks (the CA certificate does).
QString unescape(QString v)
{
    v.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
    return v;
}

} // namespace

Result parse(const QByteArray &contents)
{
    Result r;
    QHash<QString, QString> values;
    bool inSection = false;
    for (QByteArray raw : contents.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QLatin1Char(';'))) continue;
        if (line.startsWith(QLatin1Char('['))) {
            inSection = line.compare(QLatin1String("[virt-viewer]"), Qt::CaseInsensitive) == 0;
            continue;
        }
        if (!inSection) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        values.insert(line.left(eq).trimmed().toLower(), unescape(line.mid(eq + 1).trimmed()));
    }
    if (values.isEmpty()) {
        r.error = tr("This isn't a virtual machine console file (.vv).");
        return r;
    }
    const QString type = values.value(QStringLiteral("type")).toLower();
    if (type != QLatin1String("spice")) {
        r.error = type == QLatin1String("vnc")
            ? tr("This console file is for VNC. Add the virtual machine as a VNC connection instead.")
            : tr("This console file is for “%1”, which Phosphor can't open.").arg(type);
        return r;
    }
    const QString host = values.value(QStringLiteral("host"));
    const int port = values.value(QStringLiteral("port")).toInt();
    const int tlsPort = values.value(QStringLiteral("tls-port")).toInt();
    if (host.isEmpty() || (port <= 0 && tlsPort <= 0)) {
        r.error = tr("The console file doesn't say where the virtual machine is.");
        return r;
    }
    QString title = values.value(QStringLiteral("title"));
    title.remove(QStringLiteral(" - Press SHIFT+F12 to Release Cursor"));
    title.replace(QStringLiteral("%d"), QString());
    title = title.trimmed();
    // Proxmox's host is a ticket ("pvespiceproxy:…"); its proxy is the node.
    const QString proxy = values.value(QStringLiteral("proxy"));
    QString shown = host;
    if (host.startsWith(QLatin1String("pvespiceproxy:")) && !proxy.isEmpty()) {
        shown = proxy;
        shown.remove(QStringLiteral("http://"));
        const int colon = shown.lastIndexOf(QLatin1Char(':'));
        if (colon > 0) shown = shown.left(colon);
    }

    r.password = values.value(QStringLiteral("password"));
    r.deleteFile = values.value(QStringLiteral("delete-this-file")) == QLatin1String("1");
    r.connection = {
        {"id", QStringLiteral("vv-") + QUuid::createUuid().toString(QUuid::WithoutBraces)},
        {"transient", true},
        {"proto", "spice"},
        {"name", title.isEmpty() ? shown : title},
        {"host", shown},
        {"port", port > 0 ? port : tlsPort},
        {"os", "unknown"},
        {"spice", QVariantMap{
            {"address", host}, // what SPICE connects to; "host" is what people see
            {"tlsPort", tlsPort},
            {"tlsOnly", port <= 0},
            {"proxy", proxy},
            {"ca", values.value(QStringLiteral("ca"))},
            {"hostSubject", values.value(QStringLiteral("host-subject"))},
            {"resize", true},
            {"clipboard", true},
            {"viewOnly", false},
        }},
    };
    return r;
}

Result read(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        Result r;
        r.error = tr("Couldn't open %1.").arg(path);
        return r;
    }
    Result r = parse(f.read(1 << 20));
    f.close();
    if (r.deleteFile) QFile::remove(path); // its password only works once anyway
    return r;
}

} // namespace VvFile
