#pragma once

#include <QString>
#include <QVariantMap>

// virt-viewer connection files (.vv), as Proxmox VE, oVirt / RHV and
// libvirt tools hand out for a virtual machine's console. They carry a
// one-time password, so Phosphor opens them as a one-off session instead of
// saving a connection.
namespace VvFile {

struct Result
{
    QVariantMap connection; // a SPICE connection (proto "spice"), "transient": true
    QString password;
    bool deleteFile = false; // the file asks to be removed once read
    QString error;           // empty when it worked
};

// Removes the file afterwards when it asks to (delete-this-file=1, as
// Proxmox's do), like virt-viewer.
Result read(const QString &path);
Result parse(const QByteArray &contents);

} // namespace VvFile
