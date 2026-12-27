#include "bluetooth/BluetoothManager.h"

#include <QBluetoothAddress>
#include <QBluetoothServer>
#include <QDebug>

namespace {
// A longer line without a terminator is not a valid message; it is dropped
constexpr qsizetype MaxMessageSize = 64 * 1024;
}

const QBluetoothUuid BluetoothManager::ServiceUuid =
    QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort);

BluetoothManager::BluetoothManager(QObject *parent)
    : QObject(parent) {
    // Bluetooth can be turned off and on while the application runs
    connect(&m_localDevice, &QBluetoothLocalDevice::hostModeStateChanged,
            this, &BluetoothManager::onHostModeChanged);
    startListening();
}

BluetoothManager::~BluetoothManager() {
    closeSocket();
    stopListening();
}

BluetoothManager::State BluetoothManager::state() const { return m_state; }
QString BluetoothManager::deviceName() const { return m_deviceName; }
QString BluetoothManager::deviceAddress() const { return m_deviceAddress; }
QString BluetoothManager::localName() const { return m_localDevice.name(); }
QString BluetoothManager::errorString() const { return m_errorString; }

void BluetoothManager::startListening() {
    if (m_server)
        return;
    emit localNameChanged();

    if (!m_localDevice.isValid()) {
        setErrorString(tr("No Bluetooth adapter found"));
        updateState();
        return;
    }
    if (m_localDevice.hostMode() == QBluetoothLocalDevice::HostPoweredOff) {
        setErrorString(tr("Bluetooth is turned off"));
        updateState();
        return;
    }

    m_server = new QBluetoothServer(QBluetoothServiceInfo::RfcommProtocol, this);
    connect(m_server, &QBluetoothServer::newConnection,
            this, &BluetoothManager::onNewConnection);
    connect(m_server, &QBluetoothServer::errorOccurred,
            this, [this](QBluetoothServer::Error error) {
        qWarning() << "Bluetooth server error" << error;
    });

    // Also publishes the service, so the phone can find it by ServiceUuid
    m_serviceInfo = m_server->listen(ServiceUuid, QStringLiteral("Navigation"));
    if (!m_serviceInfo.isValid()) {
        qWarning() << "Bluetooth: cannot offer the service" << m_server->error();
        stopListening();
        setErrorString(tr("Cannot wait for the phone; restart Bluetooth"));
        updateState();
        return;
    }

    setErrorString({});
    updateState();
}

void BluetoothManager::stopListening() {
    if (!m_server)
        return;
    if (m_serviceInfo.isRegistered())
        m_serviceInfo.unregisterService();
    m_serviceInfo = {};
    m_server->close();
    m_server->deleteLater();
    m_server = nullptr;
}

void BluetoothManager::onHostModeChanged(QBluetoothLocalDevice::HostMode mode) {
    if (mode == QBluetoothLocalDevice::HostPoweredOff) {
        closeSocket();
        stopListening();
        setErrorString(tr("Bluetooth is turned off"));
        updateState();
    } else {
        startListening();
    }
}

void BluetoothManager::onNewConnection() {
    while (QBluetoothSocket *socket = m_server->nextPendingConnection()) {
        // One phone at a time; a second one is turned away
        if (m_socket) {
            qWarning() << "Bluetooth: refusing" << socket->peerAddress().toString()
                       << "while connected to" << m_deviceAddress;
            socket->abort();
            socket->deleteLater();
            continue;
        }

        m_socket = socket;
        m_socket->setParent(this);
        connect(m_socket, &QBluetoothSocket::disconnected,
                this, &BluetoothManager::onSocketDisconnected);
        connect(m_socket, &QBluetoothSocket::errorOccurred,
                this, [this](QBluetoothSocket::SocketError error) {
            qWarning() << "Bluetooth socket error" << error;
            onSocketDisconnected();
        });
        connect(m_socket, &QBluetoothSocket::readyRead,
                this, &BluetoothManager::onReadyRead);

        m_deviceAddress = m_socket->peerAddress().toString();
        m_deviceName = m_socket->peerName();
        if (m_deviceName.isEmpty())
            m_deviceName = m_deviceAddress;
        m_receiveBuffer.clear();
        updateState();

        // Data may have arrived together with the connection
        if (m_socket->bytesAvailable() > 0)
            onReadyRead();
    }
}

void BluetoothManager::disconnectFromDevice() {
    closeSocket();
    updateState();
}

void BluetoothManager::sendMessage(const QByteArray &message) {
    if (!m_socket)
        return;
    m_socket->write(message + '\n');
}

void BluetoothManager::onSocketDisconnected() {
    // Also reached when the phone closes the connection or goes out of range
    closeSocket();
    updateState();
}

// Splits the stream into lines; a message may arrive in several reads, and
// one read may hold several messages
void BluetoothManager::onReadyRead() {
    if (!m_socket)
        return;
    m_receiveBuffer.append(m_socket->readAll());

    qsizetype end;
    while ((end = m_receiveBuffer.indexOf('\n')) >= 0) {
        const QByteArray message = m_receiveBuffer.left(end).trimmed();
        m_receiveBuffer.remove(0, end + 1);
        if (!message.isEmpty())
            emit messageReceived(message);
        // A handler may have disconnected
        if (!m_socket)
            return;
    }

    if (m_receiveBuffer.size() > MaxMessageSize) {
        qWarning() << "Bluetooth: dropping" << m_receiveBuffer.size()
                   << "bytes without a line terminator";
        m_receiveBuffer.clear();
    }
}

void BluetoothManager::closeSocket() {
    m_receiveBuffer.clear();
    m_deviceName.clear();
    m_deviceAddress.clear();
    if (!m_socket)
        return;
    QBluetoothSocket *socket = m_socket;
    m_socket = nullptr;
    socket->disconnect(this);
    socket->abort();
    socket->deleteLater();
}

void BluetoothManager::updateState() {
    const State state = m_socket ? Connected : m_server ? Waiting : Unavailable;
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}

void BluetoothManager::setErrorString(const QString &error) {
    if (m_errorString == error)
        return;
    m_errorString = error;
    emit errorStringChanged();
}
