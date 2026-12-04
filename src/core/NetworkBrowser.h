#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QHostAddress>
#include <QSet>
#include <QTimer>

class QUdpSocket;

// Finds computers on the local network that offer screen sharing (VNC),
// Remote Desktop or SSH, the way Finder's Network section does: by asking
// over multicast DNS (Bonjour / Avahi / Zeroconf).
//
// Built in rather than using the system's Bonjour or Avahi service, so it
// works the same on macOS, Windows and Linux with nothing to install. The
// questions go out from an ordinary port as "legacy unicast" queries
// (RFC 6762, section 6.7), so the answers come straight back to us and we
// never compete with the system for port 5353.
class NetworkBrowser : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
public:
    enum Role {
        NameRole = Qt::UserRole + 1, // "Studio Mac"
        HostRole,                    // "Studio-Mac.local"
        AddressRole,                 // "192.168.1.20"
        SystemRole,                  // "macOS", "raspberryPi", ... or "unknown"
        ServicesRole,                // [{proto: "vnc", port: 5900}, ...]
        ModelRole,                   // hardware model, if the computer says ("MacBookPro18,3")
    };

    explicit NetworkBrowser(QObject *parent = nullptr);
    ~NetworkBrowser() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool active() const { return m_active; }
    void setActive(bool on);
    int count() const { return m_machines.size(); }
    bool searching() const { return m_searching; }

    Q_INVOKABLE void refresh();

    // Exposed for tests: DNS message building and parsing.
    struct Record {
        QByteArray name;
        quint16 type = 0;
        QByteArray target;      // PTR, SRV
        quint16 port = 0;       // SRV
        QHostAddress address;   // A, AAAA
        QList<QByteArray> txt;  // TXT
    };
    static QByteArray buildQuery(const QList<QPair<QByteArray, quint16>> &questions);
    static QList<Record> parseMessage(const QByteArray &message);
    // What kind of computer a machine is, from what it advertises.
    static QString guessSystem(const QString &model, const QString &host, const QSet<QString> &protos);

signals:
    void activeChanged();
    void countChanged();
    void searchingChanged();

private:
    struct Service { QByteArray type; QByteArray host; quint16 port = 0; };
    struct Machine {
        QString key;        // host name, lower case
        QString name;
        QString host;
        QString address;
        QString system;
        QString model;
        QVariantList services;
        bool operator==(const Machine &o) const {
            return key == o.key && name == o.name && host == o.host && address == o.address
                && system == o.system && model == o.model && services == o.services;
        }
    };

    void send(const QList<QPair<QByteArray, quint16>> &questions);
    void onReadyRead();
    void absorb(const QList<Record> &records);
    void askForMissing();
    void rebuild();

    QUdpSocket *m_socket = nullptr;
    QTimer m_repeat;     // ask again now and then while active
    QTimer m_settle;     // group answers before updating the list
    QTimer m_searchDone; // "searching" lasts a few seconds after each round
    bool m_active = false;
    bool m_searching = false;

    QHash<QByteArray, Service> m_instances;      // "Name._rfb._tcp.local" -> host, port
    QHash<QByteArray, QHostAddress> m_addresses; // "Host.local" -> address
    QHash<QByteArray, QByteArray> m_models;      // "Name" (device-info) -> model
    QSet<QByteArray> m_asked;                    // follow-up questions already sent this round
    QList<Machine> m_machines;
};
