#include "NetworkBrowser.h"

#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QUdpSocket>
#include <QtEndian>
#include <algorithm>

namespace {

constexpr quint16 kA = 1, kPtr = 12, kTxt = 16, kAaaa = 28, kSrv = 33;
const QHostAddress kGroup(QStringLiteral("224.0.0.251"));
constexpr quint16 kPort = 5353;

// The services Phosphor can open, and the protocol each one is.
struct Kind { const char *type; const char *proto; };
const Kind kKinds[] = {
    {"_rfb._tcp.local", "vnc"},      // Screen Sharing on macOS, RealVNC, many VNC servers
    {"_rdp._tcp.local", "rdp"},
    {"_ssh._tcp.local", "ssh"},
    {"_sftp-ssh._tcp.local", "ssh"}, // macOS Remote Login, Synology and others
};
const QByteArray kDeviceInfo = "_device-info._tcp.local";

QByteArray lower(const QByteArray &s) { return s.toLower(); }

// "Studio Mac._rfb._tcp.local" -> "Studio Mac"; "_rfb._tcp.local" -> its type
QByteArray instanceLabel(const QByteArray &instance, QByteArray *type = nullptr)
{
    for (const Kind &k : kKinds) {
        const QByteArray suffix = QByteArray(".") + k.type;
        if (lower(instance).endsWith(suffix)) {
            if (type) *type = k.type;
            return instance.left(instance.size() - suffix.size());
        }
    }
    const QByteArray suffix = "." + kDeviceInfo;
    if (lower(instance).endsWith(suffix)) {
        if (type) *type = kDeviceInfo;
        return instance.left(instance.size() - suffix.size());
    }
    return {};
}

const char *protoFor(const QByteArray &type)
{
    for (const Kind &k : kKinds)
        if (type == k.type) return k.proto;
    return nullptr;
}

void putName(QByteArray &out, const QByteArray &name)
{
    // Instance names may contain dots in the first label ("v1.2 Mac"): DNS-SD
    // names are split on the service part, so split from the known suffix.
    QByteArray type;
    const QByteArray label = instanceLabel(name, &type);
    QList<QByteArray> labels;
    if (!label.isEmpty()) {
        labels << label;
        labels << type.split('.');
    } else {
        labels = name.split('.');
    }
    for (const QByteArray &l : labels) {
        if (l.isEmpty()) continue;
        out.append(char(qMin<qsizetype>(l.size(), 63)));
        out.append(l.left(63));
    }
    out.append('\0');
}

// Reads a (possibly compressed) name at pos; advances pos past it.
bool readName(const QByteArray &m, int &pos, QByteArray *name)
{
    QByteArray result;
    int p = pos;
    bool jumped = false;
    for (int guard = 0; guard < 128; ++guard) {
        if (p >= m.size()) return false;
        const quint8 len = quint8(m[p]);
        if (len == 0) {
            if (!jumped) pos = p + 1;
            *name = result;
            return true;
        }
        if ((len & 0xC0) == 0xC0) {
            if (p + 1 >= m.size()) return false;
            const int target = ((len & 0x3F) << 8) | quint8(m[p + 1]);
            if (!jumped) pos = p + 2;
            jumped = true;
            p = target;
            continue;
        }
        if (p + 1 + len > m.size()) return false;
        if (!result.isEmpty()) result.append('.');
        result.append(m.mid(p + 1, len));
        p += 1 + len;
    }
    return false;
}

quint16 u16(const QByteArray &m, int pos) { return qFromBigEndian<quint16>(m.constData() + pos); }

} // namespace

NetworkBrowser::NetworkBrowser(QObject *parent)
    : QAbstractListModel(parent)
{
    m_repeat.setInterval(15000);
    connect(&m_repeat, &QTimer::timeout, this, &NetworkBrowser::refresh);
    m_settle.setSingleShot(true);
    m_settle.setInterval(250);
    connect(&m_settle, &QTimer::timeout, this, [this] { askForMissing(); rebuild(); });
    m_searchDone.setSingleShot(true);
    m_searchDone.setInterval(3000);
    connect(&m_searchDone, &QTimer::timeout, this, [this] {
        m_searching = false;
        emit searchingChanged();
    });
}

NetworkBrowser::~NetworkBrowser() = default;

void NetworkBrowser::setActive(bool on)
{
    if (on == m_active) return;
    m_active = on;
    emit activeChanged();
    if (on) {
        refresh();
        m_repeat.start();
    } else {
        m_repeat.stop();
    }
}

void NetworkBrowser::refresh()
{
    if (!m_socket) {
        m_socket = new QUdpSocket(this);
        // An ordinary port, not 5353: answers to these queries come back to it.
        if (!m_socket->bind(QHostAddress::AnyIPv4, 0)) {
            qWarning("Nearby: couldn't open a socket: %s", qPrintable(m_socket->errorString()));
            return;
        }
        m_socket->setSocketOption(QAbstractSocket::MulticastTtlOption, 255);
        connect(m_socket, &QUdpSocket::readyRead, this, &NetworkBrowser::onReadyRead);
    }
    m_asked.clear();
    QList<QPair<QByteArray, quint16>> questions;
    for (const Kind &k : kKinds) questions.append({k.type, kPtr});
    send(questions);
    m_searching = true;
    emit searchingChanged();
    m_searchDone.start();
}

void NetworkBrowser::send(const QList<QPair<QByteArray, quint16>> &questions)
{
    if (!m_socket || questions.isEmpty()) return;
    const QByteArray query = buildQuery(questions);
    // Ask on every network the computer is on (Wi-Fi and Ethernet, say).
    bool sent = false;
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)
            || !(flags & QNetworkInterface::CanMulticast) || (flags & QNetworkInterface::IsLoopBack))
            continue;
        bool hasIPv4 = false;
        for (const QNetworkAddressEntry &e : iface.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol) hasIPv4 = true;
        if (!hasIPv4) continue;
        m_socket->setMulticastInterface(iface);
        if (m_socket->writeDatagram(query, kGroup, kPort) > 0) sent = true;
    }
    if (!sent) m_socket->writeDatagram(query, kGroup, kPort);
}

QByteArray NetworkBrowser::buildQuery(const QList<QPair<QByteArray, quint16>> &questions)
{
    QByteArray out(12, '\0');
    qToBigEndian<quint16>(quint16(questions.size()), out.data() + 4); // QDCOUNT
    for (const auto &q : questions) {
        putName(out, q.first);
        char tail[4];
        qToBigEndian<quint16>(q.second, tail);
        qToBigEndian<quint16>(1, tail + 2); // class IN
        out.append(tail, 4);
    }
    return out;
}

QList<NetworkBrowser::Record> NetworkBrowser::parseMessage(const QByteArray &m)
{
    QList<Record> records;
    if (m.size() < 12) return records;
    const int qd = u16(m, 4), an = u16(m, 6), ns = u16(m, 8), ar = u16(m, 10);
    int pos = 12;
    for (int i = 0; i < qd; ++i) {
        QByteArray name;
        if (!readName(m, pos, &name) || pos + 4 > m.size()) return records;
        pos += 4;
    }
    for (int i = 0; i < an + ns + ar; ++i) {
        Record r;
        if (!readName(m, pos, &r.name) || pos + 10 > m.size()) return records;
        r.type = u16(m, pos);
        const int rdlen = u16(m, pos + 8);
        pos += 10;
        if (pos + rdlen > m.size()) return records;
        const int end = pos + rdlen;
        switch (r.type) {
        case kPtr: { int p = pos; readName(m, p, &r.target); break; }
        case kSrv:
            if (rdlen >= 7) {
                r.port = u16(m, pos + 4);
                int p = pos + 6;
                readName(m, p, &r.target);
            }
            break;
        case kA:
            if (rdlen == 4) r.address = QHostAddress(qFromBigEndian<quint32>(m.constData() + pos));
            break;
        case kAaaa:
            if (rdlen == 16) r.address = QHostAddress(reinterpret_cast<const quint8 *>(m.constData() + pos));
            break;
        case kTxt:
            for (int p = pos; p < end;) {
                const int len = quint8(m[p]);
                if (p + 1 + len > end) break;
                r.txt << m.mid(p + 1, len);
                p += 1 + len;
            }
            break;
        default: break;
        }
        pos = end;
        records << r;
    }
    return records;
}

void NetworkBrowser::onReadyRead()
{
    QList<Record> all;
    while (m_socket->hasPendingDatagrams()) {
        const QNetworkDatagram d = m_socket->receiveDatagram();
        all << parseMessage(d.data());
    }
    absorb(all);
    m_settle.start();
}

void NetworkBrowser::absorb(const QList<Record> &records)
{
    for (const Record &r : records) {
        switch (r.type) {
        case kPtr: {
            QByteArray type;
            if (instanceLabel(r.target, &type).isEmpty() || !protoFor(type)) break;
            Service &s = m_instances[r.target];
            s.type = type;
            break;
        }
        case kSrv: {
            QByteArray type;
            if (instanceLabel(r.name, &type).isEmpty() || !protoFor(type)) break;
            Service &s = m_instances[r.name];
            s.type = type;
            s.host = r.target;
            s.port = r.port;
            break;
        }
        case kA:
            if (!r.address.isNull()) m_addresses[lower(r.name)] = r.address;
            break;
        case kTxt: {
            QByteArray type;
            const QByteArray label = instanceLabel(r.name, &type);
            if (type != kDeviceInfo) break;
            for (const QByteArray &t : r.txt)
                if (t.startsWith("model=")) m_models[label] = t.mid(6);
            break;
        }
        default: break;
        }
    }
}

// Answers often carry everything at once; when they don't, ask for the
// missing parts (where a service is, the computer's address, its model).
void NetworkBrowser::askForMissing()
{
    QList<QPair<QByteArray, quint16>> questions;
    auto ask = [&](const QByteArray &name, quint16 type) {
        const QByteArray key = lower(name) + '/' + QByteArray::number(type);
        if (m_asked.contains(key)) return;
        m_asked.insert(key);
        questions.append({name, type});
    };
    for (auto it = m_instances.cbegin(); it != m_instances.cend(); ++it) {
        if (it->host.isEmpty()) ask(it.key(), kSrv);
        else if (!m_addresses.contains(lower(it->host))) ask(it->host, kA);
        const QByteArray label = instanceLabel(it.key());
        if (!m_models.contains(label)) ask(label + "." + kDeviceInfo, kTxt);
    }
    // Keep each message small.
    while (!questions.isEmpty()) {
        send(questions.mid(0, 8));
        questions = questions.mid(8);
    }
}

QString NetworkBrowser::guessSystem(const QString &model, const QString &host, const QSet<QString> &protos)
{
    Q_UNUSED(protos)
    // Macs say their model (MacBookPro18,3, iMac21,1, Macmini9,1, Mac14,2).
    // NAS boxes sometimes pretend to be an "Xserve" for Time Machine.
    static const QRegularExpression mac(QStringLiteral("^(MacBook|iMac|Macmini|MacPro|Mac\\d)"));
    if (mac.match(model).hasMatch()) return QStringLiteral("macOS");
    if (host.startsWith(QLatin1String("raspberrypi"), Qt::CaseInsensitive)) return QStringLiteral("raspberryPi");
    return QStringLiteral("unknown");
}

void NetworkBrowser::rebuild()
{
    // This computer's own services aren't worth listing.
    QSet<QString> own;
    for (const QHostAddress &a : QNetworkInterface::allAddresses()) own.insert(a.toString());

    QHash<QString, Machine> byHost;
    QHash<QString, QSet<QString>> protos;
    for (auto it = m_instances.cbegin(); it != m_instances.cend(); ++it) {
        const Service &s = *it;
        if (s.host.isEmpty() || !s.port) continue;
        const QString hostName = QString::fromUtf8(s.host);
        const QString key = hostName.toLower();
        const QHostAddress address = m_addresses.value(lower(s.host));
        if (!address.isNull() && own.contains(address.toString())) continue;
        Machine &m = byHost[key];
        m.key = key;
        m.host = hostName;
        if (!address.isNull()) m.address = address.toString();
        const QByteArray label = instanceLabel(it.key());
        // Prefer the name the computer uses for screen sharing.
        if (m.name.isEmpty() || s.type == "_rfb._tcp.local") m.name = QString::fromUtf8(label);
        if (m.model.isEmpty()) m.model = QString::fromUtf8(m_models.value(label));
        const QString proto = QString::fromLatin1(protoFor(s.type));
        if (protos[key].contains(proto)) continue; // ssh and sftp-ssh: one is enough
        protos[key].insert(proto);
        m.services.append(QVariantMap{{"proto", proto}, {"port", s.port}});
    }
    QList<Machine> machines;
    for (auto it = byHost.begin(); it != byHost.end(); ++it) {
        Machine m = *it;
        m.system = guessSystem(m.model, m.host, protos.value(it.key()));
        // Screen sharing first, then Remote Desktop, then SSH.
        std::sort(m.services.begin(), m.services.end(), [](const QVariant &a, const QVariant &b) {
            static const QStringList order{QStringLiteral("vnc"), QStringLiteral("rdp"), QStringLiteral("ssh")};
            return order.indexOf(a.toMap().value("proto").toString()) < order.indexOf(b.toMap().value("proto").toString());
        });
        machines.append(m);
    }
    std::sort(machines.begin(), machines.end(), [](const Machine &a, const Machine &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    if (machines == m_machines) return;
    beginResetModel();
    m_machines = machines;
    endResetModel();
    emit countChanged();
}

int NetworkBrowser::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_machines.size();
}

QVariant NetworkBrowser::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_machines.size()) return {};
    const Machine &m = m_machines.at(index.row());
    switch (role) {
    case NameRole: return m.name;
    case HostRole: return m.host;
    case AddressRole: return m.address;
    case SystemRole: return m.system;
    case ServicesRole: return m.services;
    case ModelRole: return m.model;
    default: return {};
    }
}

QHash<int, QByteArray> NetworkBrowser::roleNames() const
{
    return {
        {NameRole, "name"}, {HostRole, "host"}, {AddressRole, "address"},
        {SystemRole, "system"}, {ServicesRole, "services"}, {ModelRole, "model"},
    };
}
