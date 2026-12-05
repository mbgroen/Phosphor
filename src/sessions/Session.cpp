#include "Session.h"

#include <QSettings>
#include <QUuid>

Session::Session(const QVariantMap &connection, QObject *parent)
    : QObject(parent)
    , m_connection(connection)
    , m_sessionId(QUuid::createUuid().toString(QUuid::WithoutBraces))
{
}

Session::~Session() = default;

QString Session::status() const
{
    switch (m_status) {
    case Status::Connecting: return QStringLiteral("connecting");
    case Status::Authenticating: return QStringLiteral("authenticating");
    case Status::Connected: return QStringLiteral("connected");
    case Status::Failed: return QStringLiteral("failed");
    case Status::Closed: return QStringLiteral("closed");
    case Status::Unsupported: return QStringLiteral("unsupported");
    }
    return {};
}

void Session::setViewOnly(bool v)
{
    if (v == m_viewOnly) return;
    m_viewOnly = v;
    emit optionsChanged();
}

namespace {
QString zoomKey(const QVariantMap &connection)
{
    return QStringLiteral("zoom/") + connection.value("id").toString();
}
}

void Session::setZoom(qreal z)
{
    z = z <= 0 ? 0 : qBound(0.25, z, 4.0);
    if (qFuzzyCompare(z + 1, m_zoom + 1)) return;
    m_zoom = z;
    if (!m_connection.value("id").toString().isEmpty()) QSettings().setValue(zoomKey(m_connection), z);
    zoomChanged();
    emit optionsChanged();
}

void Session::loadZoom(qreal fallback)
{
    const QVariant saved = m_connection.value("id").toString().isEmpty() ? QVariant() : QSettings().value(zoomKey(m_connection));
    m_zoom = saved.isValid() ? qMax<qreal>(0, saved.toDouble()) : fallback;
}

void Session::provideCredentials(const QString &, const QString &, bool) {}

void Session::setStatus(Status s, const QString &message, const QString &outcome)
{
    m_status = s;
    m_message = message;
    qInfo("[%s %s] %s%s%s", qPrintable(proto()), qPrintable(host()), qPrintable(status()),
          message.isEmpty() ? "" : ": ", qPrintable(QString(message).replace(QLatin1Char('\n'), QLatin1Char(' '))));
    if (!outcome.isEmpty()) m_outcome = outcome;
    emit statusChanged();
    if (s == Status::Failed || s == Status::Closed || s == Status::Unsupported)
        emit finished();
}

bool Session::holdForTunnel()
{
    m_tunnelPorts.clear();
    if (!m_startError.isEmpty()) {
        setStatus(Status::Failed, m_startError, QStringLiteral("failed"));
        return true;
    }
    if (!m_tunnel) return false;
    if (m_tunnel->statusValue() == Status::Connected && !m_tunnel->forwardedPorts().isEmpty()) {
        m_tunnelPorts = m_tunnel->forwardedPorts();
        return false;
    }
    setStatus(Status::Connecting, tr("Connecting through %1…").arg(m_tunnel->name().isEmpty() ? m_tunnel->host() : m_tunnel->name()));
    m_waitingForTunnel = true;
    if (!m_tunnelHooked) {
        m_tunnelHooked = true;
        connect(m_tunnel, &Session::statusChanged, this, [this] {
            if (!m_waitingForTunnel || !m_tunnel || m_status == Status::Closed) return;
            switch (m_tunnel->statusValue()) {
            case Status::Connected:
                m_waitingForTunnel = false;
                start();
                break;
            case Status::Failed:
            case Status::Closed:
            case Status::Unsupported: {
                m_waitingForTunnel = false;
                const QString via = m_tunnel->name().isEmpty() ? m_tunnel->host() : m_tunnel->name();
                const QString why = m_tunnel->message();
                setStatus(Status::Failed,
                          why.isEmpty() ? tr("Couldn't connect through %1.").arg(via)
                                        : tr("Couldn't connect through %1. %2").arg(via, why),
                          QStringLiteral("unreachable"));
                break;
            }
            default:
                break; // still connecting, or asking for a password
            }
        });
    }
    const Status t = m_tunnel->statusValue();
    if (t == Status::Failed || t == Status::Closed) m_tunnel->reconnect();
    else if (!m_tunnelStarted) m_tunnel->start();
    m_tunnelStarted = true;
    return true;
}

QString Session::unreachableThroughTunnel() const
{
    const QString via = m_tunnel ? (m_tunnel->name().isEmpty() ? m_tunnel->host() : m_tunnel->name()) : QString();
    return tr("%1 couldn't reach %2. Check the name, and that the computer is on.").arg(via, host());
}

QByteArray Session::connectHost() const
{
    return m_tunnelPorts.isEmpty() ? host().toUtf8() : QByteArrayLiteral("127.0.0.1");
}

int Session::connectPort(int index, int port) const
{
    return index < m_tunnelPorts.size() ? m_tunnelPorts.at(index) : port;
}

void UnsupportedSession::start()
{
    const QString p = proto().toUpper();
    setStatus(Status::Unsupported,
              tr("%1 sessions are not available in this build.").arg(p),
              QStringLiteral("failed"));
}

void UnsupportedSession::stop()
{
    setStatus(Status::Closed, {}, QStringLiteral("completed"));
}
