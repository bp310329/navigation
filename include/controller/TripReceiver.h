#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <optional>
#include <QObject>
#include <QtQml/qqmlregistration.h>

#include "data/Position.h"
#include "data/TripParser.h"

class LocationProvider;
class RoutingService;

// Turns a route sent from the phone into a calculated route, with the
// phone's vehicle and road preferences (format: see TripParser). The route
// starts at the current position, goes through the stops and returns to the
// trip's start. Without a position fix the calculation waits for the first one.
class TripReceiver : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")

public:
    TripReceiver(LocationProvider *locationProvider,
                 RoutingService *routingService,
                 QObject *parent = nullptr);

public slots:
    // Returns false and ignores the data when it is not a valid route;
    // `error` (if given) then says why
    bool receive(const QByteArray &data, QString *error = nullptr);

signals:
    // A valid route arrived; emitted before its calculation starts
    void tripReceived(int stopCount);
    // The data was not a usable route; `reason` says why
    void tripRejected(const QString &reason);

private:
    void onPositionUpdated(const Position &position);
    void calculate(const Position &position);

    LocationProvider *m_locationProvider;
    RoutingService *m_routingService;
    std::optional<Trip> m_pendingTrip; // waiting for a position fix
};
