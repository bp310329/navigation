#include "data/TripParser.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <algorithm>
#include <cmath>

namespace {
std::optional<Trip> fail(QString *error, const QString &message) {
    if (error)
        *error = message;
    return std::nullopt;
}

bool isCoordinate(const QJsonObject &object) {
    const QJsonValue lat = object.value("lat");
    const QJsonValue lon = object.value("lon");
    if (!lat.isDouble() || !lon.isDouble())
        return false;
    const double latitude = lat.toDouble();
    const double longitude = lon.toDouble();
    return std::isfinite(latitude) && std::isfinite(longitude)
        && latitude >= -90.0 && latitude <= 90.0
        && longitude >= -180.0 && longitude <= 180.0;
}

// JSON numbers are doubles; "order" has to be a whole one
bool isInteger(const QJsonValue &value) {
    return value.isDouble() && std::isfinite(value.toDouble())
        && value.toDouble() == std::trunc(value.toDouble());
}
}

std::optional<Trip> TripParser::parse(const QByteArray &data, QString *error) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
        return fail(error, QStringLiteral("invalid JSON"));
    const QJsonObject object = document.object();

    if (object.value("type").toString() != QLatin1String("route"))
        return fail(error, QStringLiteral("unsupported message type: %1")
                               .arg(object.value("type").toString()));
    if (!isInteger(object.value("version")) || object.value("version").toInt() != Version)
        return fail(error, QStringLiteral("unsupported version"));

    Trip trip;

    const QJsonValue vehicle = object.value("vehicle");
    if (vehicle.isUndefined() || vehicle.toString() == QLatin1String("car"))
        trip.options.vehicle = RouteOptions::Vehicle::Car;
    else if (vehicle.toString() == QLatin1String("motorcycle"))
        trip.options.vehicle = RouteOptions::Vehicle::Motorcycle;
    // The phone app sends "bike"
    else if (vehicle.toString() == QLatin1String("bike")
             || vehicle.toString() == QLatin1String("bicycle"))
        trip.options.vehicle = RouteOptions::Vehicle::Bicycle;
    else
        return fail(error, QStringLiteral("unsupported vehicle: %1")
                               .arg(QString::fromUtf8(QJsonDocument(QJsonArray { vehicle }).toJson(QJsonDocument::Compact)).mid(1).chopped(1)));

    const QJsonValue scenicRoads = object.value("scenicRoads");
    if (!scenicRoads.isUndefined() && !scenicRoads.isBool())
        return fail(error, QStringLiteral("invalid scenicRoads"));
    trip.options.scenicRoads = scenicRoads.toBool(false);

    const QJsonValue start = object.value("start");
    if (!start.isUndefined()) {
        if (!start.isObject() || !isCoordinate(start.toObject()))
            return fail(error, QStringLiteral("invalid start"));
        trip.start = QGeoCoordinate(start.toObject().value("lat").toDouble(),
                                    start.toObject().value("lon").toDouble());
    }

    const QJsonValue poisValue = object.value("pois");
    if (!poisValue.isArray() || poisValue.toArray().isEmpty())
        return fail(error, QStringLiteral("no stops"));
    const QJsonArray pois = poisValue.toArray();
    if (pois.size() > MaxStops)
        return fail(error, QStringLiteral("too many stops (at most %1)").arg(MaxStops));

    QList<std::pair<double, Destination>> ordered;
    ordered.reserve(pois.size());
    for (const QJsonValue &value : pois) {
        const QJsonObject poi = value.toObject();
        if (!value.isObject() || !isCoordinate(poi))
            return fail(error, QStringLiteral("invalid stop location"));
        if (!isInteger(poi.value("order")))
            return fail(error, QStringLiteral("invalid stop order"));

        Destination stop;
        stop.latitude = poi.value("lat").toDouble();
        stop.longitude = poi.value("lon").toDouble();
        stop.name = poi.value("name").toString();
        ordered.append({ poi.value("order").toDouble(), stop });
    }

    std::sort(ordered.begin(), ordered.end(),
              [](const auto &a, const auto &b) { return a.first < b.first; });
    for (qsizetype i = 1; i < ordered.size(); ++i) {
        if (ordered.at(i).first == ordered.at(i - 1).first)
            return fail(error, QStringLiteral("duplicate stop order"));
    }

    for (const auto &entry : std::as_const(ordered))
        trip.stops.append(entry.second);
    return trip;
}
