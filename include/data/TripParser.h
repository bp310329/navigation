#pragma once

#include <QByteArray>
#include <QGeoCoordinate>
#include <QList>
#include <QString>
#include <optional>

#include "data/Destination.h"
#include "routing/Route.h"

// A route planned on the phone: the places to visit, in order, and how to
// get there. The route returns to `start` after the last stop.
struct Trip {
    QList<Destination> stops;   // the places to visit, without the return
    RouteOptions options;
    QGeoCoordinate start;       // invalid when the phone sent none
};

// Parses a route sent from the phone (protocol version 1):
//
//   { "type": "route", "version": 1,
//     "vehicle": "motorcycle",          // "car", "motorcycle" or "bike" ("bicycle")
//     "scenicRoads": true,              // prefer quieter roads
//     "start": { "lat": 52.2297, "lon": 21.0122 },
//     "pois": [ { "order": 1, "id": "node/123", "name": "Castle",
//                 "category": "historic=castle", "lat": 52.1, "lon": 21.2 }, ... ] }
//
// The stops are visited by ascending "order". The route starts at the
// current position and ends back at "start", where the trip was planned to
// begin. "vehicle", "scenicRoads" and "start" are optional (car, no scenic
// roads, back to the current position), as are a stop's "name", "id" and
// "category".
class TripParser {
public:
    static constexpr int Version = 1;
    // Valhalla accepts 20 locations per request by default: the current
    // position, the stops and the return to the start
    static constexpr int MaxStops = 18;

    // Without a value, `error` (if given) says what is wrong, for the reply to the phone
    static std::optional<Trip> parse(const QByteArray &data, QString *error = nullptr);
};
