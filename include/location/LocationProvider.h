#pragma once

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include "data/Position.h"
#include "location/SerialGpsSource.h"

class QGeoPositionInfo;

// The current position from the GPS receiver on the serial port
class LocationProvider : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")

    // There is a current fix
    Q_PROPERTY(bool locationAvailable READ locationAvailable NOTIFY locationAvailableChanged)
    // The last position; stays valid after the fix is lost
    Q_PROPERTY(Position position READ position NOTIFY positionUpdated)

public:
    explicit LocationProvider(const QString &gpsPort = QStringLiteral("/dev/serial0"),
                              QObject *parent = nullptr);

    bool locationAvailable() const;
    Position position() const;

    void start();

signals:
    void positionUpdated(const Position &position);
    void locationAvailableChanged();

private:
    void onPositionUpdated(const QGeoPositionInfo &info);
    void setLocationAvailable(bool available);

    SerialGpsSource m_source;
    QTimer m_fixTimeout; // runs out when positions stop arriving
    bool m_locationAvailable = false;
    Position m_position;
};
