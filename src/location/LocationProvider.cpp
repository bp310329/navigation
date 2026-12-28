#include "location/LocationProvider.h"

#include <QGeoPositionInfo>

namespace {
// Without a new position for this long the fix counts as lost. The receiver
// reports once a second, so a single missed update is tolerated.
constexpr int FixTimeoutMs = 3000;
}

LocationProvider::LocationProvider(const QString &gpsPort, QObject *parent)
    : QObject(parent),
      m_source(gpsPort) {
    m_fixTimeout.setInterval(FixTimeoutMs);
    m_fixTimeout.setSingleShot(true);
    connect(&m_fixTimeout, &QTimer::timeout,
            this, [this] { setLocationAvailable(false); });

    connect(&m_source, &QGeoPositionInfoSource::positionUpdated,
            this, &LocationProvider::onPositionUpdated);
    connect(&m_source, &QGeoPositionInfoSource::errorOccurred,
            this, [this] { setLocationAvailable(false); });
}

bool LocationProvider::locationAvailable() const {
    return m_locationAvailable;
}

Position LocationProvider::position() const {
    return m_position;
}

void LocationProvider::start() {
    m_source.startUpdates();
}

void LocationProvider::onPositionUpdated(const QGeoPositionInfo &info) {
    Position position;
    position.latitude = info.coordinate().latitude();
    position.longitude = info.coordinate().longitude();
    if (info.hasAttribute(QGeoPositionInfo::GroundSpeed))
        position.speed = info.attribute(QGeoPositionInfo::GroundSpeed);
    if (info.hasAttribute(QGeoPositionInfo::Direction)) {
        position.heading = info.attribute(QGeoPositionInfo::Direction);
        position.hasHeading = true;
    }
    position.valid = info.isValid();

    m_position = position;
    emit positionUpdated(m_position);
    setLocationAvailable(m_position.valid);
    m_fixTimeout.start();
}

void LocationProvider::setLocationAvailable(bool available) {
    if (m_locationAvailable == available)
        return;
    m_locationAvailable = available;
    emit locationAvailableChanged();
}
