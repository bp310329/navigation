#pragma once

#include <QBluetoothLocalDevice>
#include <QBluetoothServiceInfo>
#include <QBluetoothSocket>
#include <QBluetoothUuid>
#include <QObject>
#include <QtQml/qqmlregistration.h>

class QBluetoothServer;

// Connection to the phone over Bluetooth Classic (RFCOMM). This device is
// the server: it offers a service and waits, and the phone connects to it.
// One phone at a time; the incoming data is split into messages.
//
// Protocol: this device offers an RFCOMM service with ServiceUuid. Both sides
// send UTF-8 JSON messages, one per line, each terminated by '\n'.
class BluetoothManager : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    // Name and address of the connected phone
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY stateChanged)
    Q_PROPERTY(QString deviceAddress READ deviceAddress NOTIFY stateChanged)
    // Bluetooth name of this device, as the phone sees it
    Q_PROPERTY(QString localName READ localName NOTIFY localNameChanged)
    // Why the phone cannot connect, while Unavailable
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    enum State {
        Unavailable,    // Bluetooth is off or the service cannot be offered
        Waiting,        // waiting for the phone to connect
        Connected,
    };
    Q_ENUM(State)

    // Serial Port Profile; the phone app connects to the service with this UUID
    static const QBluetoothUuid ServiceUuid;

    explicit BluetoothManager(QObject *parent = nullptr);
    ~BluetoothManager() override;

    State state() const;
    QString deviceName() const;
    QString deviceAddress() const;
    QString localName() const;
    QString errorString() const;

    // Closes the connection to the phone; it can connect again later
    Q_INVOKABLE void disconnectFromDevice();

    // Sends one message; the line terminator is added here
    void sendMessage(const QByteArray &message);

signals:
    void stateChanged();
    void localNameChanged();
    void errorStringChanged();
    // One complete message from the phone, without the line terminator
    void messageReceived(const QByteArray &message);

private:
    void startListening();
    void stopListening();
    void onHostModeChanged(QBluetoothLocalDevice::HostMode mode);
    void onNewConnection();
    void onSocketDisconnected();
    void onReadyRead();
    void closeSocket();
    void updateState();
    void setErrorString(const QString &error);

    QBluetoothLocalDevice m_localDevice;
    QBluetoothServer *m_server = nullptr;
    QBluetoothServiceInfo m_serviceInfo;
    QBluetoothSocket *m_socket = nullptr;
    QByteArray m_receiveBuffer;

    State m_state = Unavailable;
    QString m_deviceName;
    QString m_deviceAddress;
    QString m_errorString;
};
