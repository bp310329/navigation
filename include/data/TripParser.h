#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <optional>

#include "data/Destination.h"
#include "routing/Route.h"

// A route planned on the phone: the places to visit, in order, and how to
// drive there
struct Trip {
    QList<Destination> stops;   // the last one is the final destination
    RouteOptions options;
};

// Parses a route sent from the phone (protocol version 1):
//
//   { "type": "route", "version": 1,
//     "vehicle": "motorcycle",          // "car" or "motorcycle"
//     "scenicRoads": true,              // prefer smaller roads to motorways
//     "start": { "lat": 52.2297, "lon": 21.0122 },
//     "pois": [ { "order": 1, "id": "node/123", "name": "Castle",
//                 "category": "historic=castle", "lat": 52.1, "lon": 21.2 }, ... ] }
//
// The stops are visited by ascending "order". "vehicle" and "scenicRoads"
// are optional (car, no scenic roads), as are a stop's "name", "id" and
// "category". "start" is where the route was planned from on the phone; it
// is not used, the route starts at the current position.
class TripParser {
public:
    static constexpr int Version = 1;
    // Valhalla accepts 20 locations per request by default, one of them is the start
    static constexpr int MaxStops = 19;

    // Without a value, `error` (if given) says what is wrong, for the reply to the phone
    static std::optional<Trip> parse(const QByteArray &data, QString *error = nullptr);
};
