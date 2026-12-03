#pragma once

#include <QHash>
#include <QObject>
#include <QTimer>

class ConnectionStore;
class QTcpSocket;

// Checks in the background whether each saved computer answers on its port,
// so the list can show a live "online" dot. It only opens and closes a TCP
// connection; nothing is sent.
class Reachability : public QObject
{
    Q_OBJECT
public:
    explicit Reachability(ConnectionStore *store, QObject *parent = nullptr);

    Q_INVOKABLE void refresh();

private:
    void probe(const QString &id, const QString &host, int port);

    ConnectionStore *m_store;
    QTimer m_timer;
    QHash<QString, QTcpSocket *> m_inFlight;
};
