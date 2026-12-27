#include "controller/TripReceiver.h"

#include <QDebug>

#include "location/LocationProvider.h"
#include "routing/RoutingService.h"

TripReceiver::TripReceiver(LocationProvider *locationProvider,
                           RoutingService *routingService,
                           QObject *parent)
    : QObject(parent),
      m_locationProvider(locationProvider),
      m_routingService(routingService) {
    connect(m_locationProvider, &LocationProvider::positionUpdated,
            this, &TripReceiver::onPositionUpdated);
}

bool TripReceiver::receive(const QByteArray &data, QString *error) {
    QString reason;
    const std::optional<Trip> trip = TripParser::parse(data, &reason);
    if (!trip) {
        qWarning().noquote() << "TripReceiver: ignoring route:" << reason
                             << "| received:" << QString::fromUtf8(data.left(500));
        if (error)
            *error = reason;
        emit tripRejected(reason);
        return false;
    }

    m_pendingTrip = *trip;
    emit tripReceived(int(m_pendingTrip->stops.size()));

    const Position position = m_locationProvider->position();
    if (position.valid)
        calculate(position);
    return true;
}

void TripReceiver::onPositionUpdated(const Position &position) {
    if (m_pendingTrip && position.valid)
        calculate(position);
}

void TripReceiver::calculate(const Position &position) {
    const Trip trip = *m_pendingTrip;
    m_pendingTrip.reset();

    // The trip is a loop: after the last stop it returns to where it was
    // planned to begin, or else to where it is started from
    const QGeoCoordinate home = trip.start.isValid() ? trip.start : position.coordinate();
    Destination back;
    back.name = tr("Starting point");
    back.latitude = home.latitude();
    back.longitude = home.longitude();
    const QList<Destination> stops = trip.stops + QList<Destination> { back };

    // No heading: the phone app sends none, and it changes which road the
    // start is placed on, so the route could differ from the phone's
    m_routingService->calculateRoute(position.coordinate(), stops, -1.0, trip.options);
}
