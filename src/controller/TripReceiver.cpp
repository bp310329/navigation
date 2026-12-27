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
        qWarning().noquote() << "TripReceiver: ignoring route:" << reason;
        if (error)
            *error = reason;
        emit tripRejected();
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
    m_routingService->calculateRoute(position.coordinate(), trip.stops,
                                     position.hasHeading ? position.heading : -1.0,
                                     trip.options);
}
