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
