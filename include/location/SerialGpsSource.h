#pragma once

#include <QNmeaPositionInfoSource>
#include <QSerialPort>
#include <QTimer>

// GPS receiver sending NMEA sentences over a serial port. Reports positions at
// the receiver's own rate, and only while it has a fix. The port is reopened
// automatically when it cannot be opened or goes silent.
class SerialGpsSource : public QNmeaPositionInfoSource {
    Q_OBJECT

public:
    explicit SerialGpsSource(const QString &portName,
                             qint32 baudRate = QSerialPort::Baud9600,
                             QObject *parent = nullptr);
    ~SerialGpsSource() override;

public slots:
    void startUpdates() override;
    void stopUpdates() override;

private:
    void openPort();
    void onSilence();
    void logProblem(const QString &problem);

    QSerialPort m_port;
    QTimer m_silenceTimer;  // runs out when no data arrives
    bool m_problemLogged = false;
};
