#pragma once

#include <QObject>
#include <QVariantMap>

// Turns what people type in the quick-connect bar into a connection:
//   pc01.example.lan          → RDP
//   user@server:3389          → RDP with user name
//   DOMAIN\user@server        → RDP with domain
//   ssh user@server[:port]    → SSH
//   vnc host.local[:5901]     → VNC        (also vnc://host.local:5901)
//   host.local:5900…5999      → VNC (port in the VNC range)
//   host.local:1              → VNC display :1 (= port 5901)
class QuickConnect : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QVariantMap parse(const QString &text) const;
};
