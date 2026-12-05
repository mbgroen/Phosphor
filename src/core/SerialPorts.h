#pragma once

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

// The serial ports on this computer, for the connection editor and quick
// connect: USB serial adapters, a Raspberry Pi's console cable, a built-in
// port. Exposed to QML as "SerialPorts".
class SerialPorts : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // [{port, name, detail, usbId}], USB adapters first. `port` is what goes
    // in a connection's host ("cu.usbserial-110", "COM3", "ttyUSB0").
    Q_INVOKABLE QVariantList list() const;

    // The port to open for a saved connection: its own port when present,
    // otherwise the port the same USB adapter now has (macOS and Linux name
    // a port after the USB socket it's in). Empty `usbId` keeps `port`.
    static QString resolve(const QString &port, const QString &usbId);
};
