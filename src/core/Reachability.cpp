#include "Reachability.h"
#include "ConnectionStore.h"
#include "SerialPorts.h"

#include <QSerialPortInfo>

#include <QTcpSocket>

namespace {
constexpr int kIntervalMs = 30000;
constexpr int kTimeoutMs = 2500;
}

Reachability::Reachability(ConnectionStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
    m_timer.setInterval(kIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, &Reachability::refresh);
    // New or edited connections get checked right away.
    connect(store, &ConnectionStore::countsChanged, this, &Reachability::refresh);
    m_timer.start();
    QTimer::singleShot(300, this, &Reachability::refresh);
}

void Reachability::refresh()
{
    for (int row = 0; row < m_store->rowCount(); ++row) {
        const QModelIndex idx = m_store->index(row);
        const QString id = idx.data(ConnectionStore::IdRole).toString();
        const QString host = idx.data(ConnectionStore::HostRole).toString();
        const QString proto = idx.data(ConnectionStore::ProtoRole).toString();
        if (proto == QLatin1String("serial")) {
            // Online while its USB adapter (or port) is plugged in.
            const QString usbId = m_store->get(id).value("serial").toMap().value("usbId").toString();
            const QString port = SerialPorts::resolve(host, usbId);
            bool present = false;
            for (const QSerialPortInfo &p : QSerialPortInfo::availablePorts())
                if (p.portName() == port || p.systemLocation() == port) present = true;
            m_store->setReachable(id, present ? QStringLiteral("online") : QStringLiteral("offline"));
            continue;
        }
        // Behind a jump host: only the jump host can tell.
        if (!m_store->get(id).value("via").toString().isEmpty()) continue;
        int port = idx.data(ConnectionStore::PortRole).toInt();
        if (port <= 0) port = m_store->defaultPort(proto);
        if (!host.isEmpty() && !m_inFlight.contains(id))
            probe(id, host, port);
    }
}

void Reachability::probe(const QString &id, const QString &host, int port)
{
    auto *socket = new QTcpSocket(this);
    m_inFlight.insert(id, socket);

    auto finish = [this, id, socket](bool online) {
        if (m_inFlight.value(id) != socket) return;
        m_inFlight.remove(id);
        m_store->setReachable(id, online ? QStringLiteral("online") : QStringLiteral("offline"));
        socket->abort();
        socket->deleteLater();
    };

    connect(socket, &QTcpSocket::connected, this, [finish] { finish(true); });
    connect(socket, &QTcpSocket::errorOccurred, this, [finish] { finish(false); });
    QTimer::singleShot(kTimeoutMs, socket, [finish] { finish(false); });
    socket->connectToHost(host, quint16(port));
}
