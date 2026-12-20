#include "location/SerialGpsSource.h"

#include <QDebug>

namespace {
// The receiver sends sentences every second, with or without a fix, so this
// long without any data means the port is not working
constexpr int SilenceTimeoutMs = 5000;
}

SerialGpsSource::SerialGpsSource(const QString &portName, qint32 baudRate,
                                 QObject *parent)
    : QNmeaPositionInfoSource(RealTimeMode, parent) {
    m_port.setPortName(portName);
    m_port.setBaudRate(baudRate);
    setDevice(&m_port);

    // An unplugged USB receiver is not always reported as a port error (reads
    // may just return nothing), so watch for silence instead of errors
    m_silenceTimer.setInterval(SilenceTimeoutMs);
    connect(&m_silenceTimer, &QTimer::timeout, this, &SerialGpsSource::onSilence);
    connect(&m_port, &QSerialPort::readyRead, this, [this] {
        m_silenceTimer.start();
        m_problemLogged = false;
    });
}

SerialGpsSource::~SerialGpsSource() {
    SerialGpsSource::stopUpdates();
}

void SerialGpsSource::startUpdates() {
    if (m_silenceTimer.isActive())
        return;
    m_silenceTimer.start();
    openPort();
}

void SerialGpsSource::stopUpdates() {
    m_silenceTimer.stop();
    QNmeaPositionInfoSource::stopUpdates();
    if (m_port.isOpen())
        m_port.close();
}

void SerialGpsSource::openPort() {
    if (m_port.open(QIODevice::ReadOnly))
        QNmeaPositionInfoSource::startUpdates();
    else
        logProblem(m_port.errorString());
}

void SerialGpsSource::onSilence() {
    if (m_port.isOpen())
        logProblem(QStringLiteral("no data received"));
    stopUpdates();
    startUpdates();
}

// Logs once until data arrives again, not on every retry
void SerialGpsSource::logProblem(const QString &problem) {
    if (!m_problemLogged)
        qWarning().noquote() << "GPS:" << m_port.portName() << "-" << problem;
    m_problemLogged = true;
}
