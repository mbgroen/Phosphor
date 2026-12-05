#include "SerialSession.h"

#include "core/SerialPorts.h"
#include "terminal/Terminal.h"

#include <QSerialPort>
#include <QTimer>

SerialSession::SerialSession(const QVariantMap &connection, QObject *parent)
    : Session(connection, parent)
    , m_term(new Terminal(this))
{
    connect(m_term, &Terminal::output, this, &SerialSession::send);
    connect(m_term, &Terminal::titleChanged, this, [this] {
        if (!m_term->title().isEmpty()) m_serverName = m_term->title();
        emit frameSizeChanged();
    });
}

SerialSession::~SerialSession()
{
    close();
}

void SerialSession::start()
{
    close();
    m_wasConnected = false;
    const QVariantMap opts = m_connection.value("serial").toMap();
    const QString port = SerialPorts::resolve(host(), opts.value("usbId").toString());
    setStatus(Status::Connecting, tr("Opening %1…").arg(port));

    m_port = new QSerialPort(this);
    m_port->setPortName(port);
    const int baud = opts.value("baud").toInt();
    m_port->setBaudRate(baud > 0 ? baud : 115200);
    switch (opts.value("dataBits").toInt()) {
    case 5: m_port->setDataBits(QSerialPort::Data5); break;
    case 6: m_port->setDataBits(QSerialPort::Data6); break;
    case 7: m_port->setDataBits(QSerialPort::Data7); break;
    default: m_port->setDataBits(QSerialPort::Data8); break;
    }
    const QString parity = opts.value("parity").toString();
    m_port->setParity(parity == QLatin1String("even") ? QSerialPort::EvenParity
                      : parity == QLatin1String("odd") ? QSerialPort::OddParity
                      : parity == QLatin1String("mark") ? QSerialPort::MarkParity
                      : parity == QLatin1String("space") ? QSerialPort::SpaceParity
                                                         : QSerialPort::NoParity);
    m_port->setStopBits(opts.value("stopBits").toInt() == 2 ? QSerialPort::TwoStop : QSerialPort::OneStop);
    const QString flow = opts.value("flow").toString();
    m_port->setFlowControl(flow == QLatin1String("hardware") ? QSerialPort::HardwareControl
                           : flow == QLatin1String("software") ? QSerialPort::SoftwareControl
                                                               : QSerialPort::NoFlowControl);

    if (!m_port->open(QIODevice::ReadWrite)) {
        const QString why = openError();
        close();
        setStatus(Status::Failed, why, QStringLiteral("unreachable"));
        return;
    }
    connect(m_port, &QSerialPort::readyRead, this, [this] {
        if (m_port) m_term->feed(m_port->readAll());
    });
    connect(m_port, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError e) {
        // Unplugging the adapter shows up as a resource error.
        if (e != QSerialPort::ResourceError && e != QSerialPort::PermissionError) return;
        const QString name = m_port ? m_port->portName() : host();
        QTimer::singleShot(0, this, [this, name] {
            close();
            if (m_status == Status::Connected)
                setStatus(Status::Failed, tr("%1 was disconnected. Check the cable, then try again.").arg(name),
                          QStringLiteral("lost"));
        });
    });

    m_wasConnected = true;
    // "115200 8N1"-style summary, as people write it on equipment labels.
    const QString line = QStringLiteral("%1 %2%3%4")
                             .arg(m_port->baudRate())
                             .arg(int(m_port->dataBits()))
                             .arg(parity.isEmpty() || parity == QLatin1String("none") ? QStringLiteral("N")
                                                                                     : parity.left(1).toUpper())
                             .arg(m_port->stopBits() == QSerialPort::TwoStop ? 2 : 1);
    m_serverName = QStringLiteral("%1 · %2").arg(port, line);
    m_frameSize = QSize(m_term->cols(), m_term->rows());
    emit frameSizeChanged();
    setStatus(Status::Connected);
    // Most consoles print nothing until you press Return; nudge them so a
    // prompt appears, as a person would.
    if (opts.value("wake", true).toBool()) send("\r");
}

QString SerialSession::openError() const
{
    const QString name = m_port->portName();
    switch (m_port->error()) {
    case QSerialPort::DeviceNotFoundError:
        return tr("%1 isn't connected. Plug in the serial cable, or choose its port under Edit.").arg(name);
    case QSerialPort::PermissionError:
#if defined(Q_OS_LINUX)
        return tr("Phosphor isn't allowed to open %1, or another program is using it. To allow it, run "
                  "“sudo usermod -aG dialout $USER”, then sign out and in again.").arg(name);
#else
        return tr("%1 is in use by another program. Close it there, then try again.").arg(name);
#endif
    case QSerialPort::OpenError:
        return tr("%1 is already open in Phosphor.").arg(name);
    case QSerialPort::UnsupportedOperationError:
        return tr("%1 doesn't support these settings (speed, data bits, parity or flow control).").arg(name);
    default:
        return tr("Couldn't open %1: %2").arg(name, m_port->errorString());
    }
}

void SerialSession::stop()
{
    close();
    if (m_status == Status::Connecting || m_status == Status::Connected)
        setStatus(Status::Closed, {}, m_wasConnected ? QStringLiteral("completed") : QStringLiteral("failed"));
}

void SerialSession::close()
{
    if (!m_port) return;
    QSerialPort *p = m_port;
    m_port = nullptr;
    p->disconnect(this);
    if (p->isOpen()) p->close();
    p->deleteLater();
}

void SerialSession::send(const QByteArray &bytes)
{
    if (m_port && m_status == Status::Connected && !m_viewOnly) m_port->write(bytes);
}

void SerialSession::setTerminalSize(int rows, int cols)
{
    m_term->resize(rows, cols);
    if (m_status == Status::Connected) {
        m_frameSize = QSize(m_term->cols(), m_term->rows());
        emit frameSizeChanged();
    }
}

QImage SerialSession::snapshotImage()
{
    if (m_status != Status::Connected) return {};
    return m_term->snapshot();
}

void SerialSession::sendBreak()
{
    if (!m_port || m_status != Status::Connected) return;
    m_port->setBreakEnabled(true);
    QTimer::singleShot(300, this, [this] {
        if (m_port) m_port->setBreakEnabled(false);
    });
}
