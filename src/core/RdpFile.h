#pragma once

#include <QString>
#include <QVariantMap>

// Reads and writes Microsoft .rdp files (UTF-16 or UTF-8 "key:type:value" lines).
namespace RdpFile {
QVariantMap read(const QString &path);
bool write(const QVariantMap &connection, const QString &path);
}
