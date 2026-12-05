#pragma once

#include "Session.h"

class QSerialPort;
class Terminal;

// A serial console: routers and switches, a Raspberry Pi on a USB serial
// cable, a server's serial port. The terminal is the same as SSH's.
//
// The connection's host is the port ("cu.usbserial-110", "COM3",
// "ttyUSB0"); its "serial" options hold the speed and line settings, and
// the USB adapter's identity so the port is found again after the adapter
// moves to another USB socket.
class SerialSession : public Session
{
    Q_OBJECT
public:
    explicit SerialSession(const QVariantMap &connection, QObject *parent = nullptr);
    ~SerialSession() override;

    void start() override;
    void stop() override;
    void reconnect() override { start(); }

    Terminal *terminal() const override { return m_term; }
    void setTerminalSize(int rows, int cols) override;
    QImage snapshotImage() override;
    void sendBreak() override;

private:
    void send(const QByteArray &bytes);
    void close();
    QString openError() const;

    Terminal *m_term = nullptr;
    QSerialPort *m_port = nullptr;
    bool m_wasConnected = false;
};
