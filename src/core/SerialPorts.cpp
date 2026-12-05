#include "SerialPorts.h"

#include <QSerialPortInfo>

#include <algorithm>

namespace {

// "vid:pid:serial", enough to find the same adapter on another port.
QString usbIdOf(const QSerialPortInfo &p)
{
    if (!p.hasVendorIdentifier()) return {};
    return QStringLiteral("%1:%2:%3")
        .arg(p.vendorIdentifier(), 4, 16, QLatin1Char('0'))
        .arg(p.productIdentifier(), 4, 16, QLatin1Char('0'))
        .arg(p.serialNumber());
}

// Ports nobody connects a console to.
bool skip(const QSerialPortInfo &p)
{
    const QString n = p.portName();
#ifdef Q_OS_MACOS
    // Each port shows up twice; cu.* is the one for calling out.
    if (n.startsWith(QLatin1String("tty."))) return true;
    // Macs have no built-in serial port: what's left without a USB identity
    // is Bluetooth (headphones, named after their owner) and debug ports.
    if (!p.hasVendorIdentifier() && !n.contains(QLatin1String("usb"), Qt::CaseInsensitive)
        && !n.startsWith(QLatin1String("cu.SLAB")) && !n.startsWith(QLatin1String("cu.wch")))
        return true;
#endif
#ifdef Q_OS_LINUX
    // The kernel lists ttyS0…ttyS31 whether or not there's hardware behind them.
    if (n.startsWith(QLatin1String("ttyS")) && !p.hasVendorIdentifier() && p.description().isEmpty()) return true;
#endif
    Q_UNUSED(n)
    return false;
}

} // namespace

QVariantList SerialPorts::list() const
{
    QList<QSerialPortInfo> ports;
    for (const QSerialPortInfo &p : QSerialPortInfo::availablePorts())
        if (!skip(p)) ports.append(p);
    std::stable_sort(ports.begin(), ports.end(), [](const QSerialPortInfo &a, const QSerialPortInfo &b) {
        if (a.hasVendorIdentifier() != b.hasVendorIdentifier()) return a.hasVendorIdentifier();
        return a.portName() < b.portName();
    });
    QVariantList out;
    for (const QSerialPortInfo &p : ports) {
        QString name = p.description();
        if (name.isEmpty() || name == QLatin1String("n/a")) name = p.portName();
        QStringList detail;
        if (!p.manufacturer().isEmpty() && !name.contains(p.manufacturer(), Qt::CaseInsensitive))
            detail << p.manufacturer();
        detail << p.portName();
        out.append(QVariantMap{
            {"port", p.portName()},
            {"name", name},
            {"detail", detail.join(QStringLiteral(" · "))},
            {"usbId", usbIdOf(p)},
        });
    }
    return out;
}

QString SerialPorts::resolve(const QString &port, const QString &usbId)
{
    const QList<QSerialPortInfo> ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &p : ports)
        if (p.portName() == port || p.systemLocation() == port) return port;
    if (usbId.isEmpty()) return port;
    for (const QSerialPortInfo &p : ports)
        if (!skip(p) && usbIdOf(p) == usbId) return p.portName();
    return port;
}
