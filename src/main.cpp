#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

#include "bluetooth/BluetoothManager.h"
#include "controller/NavigationController.h"
#include "controller/TripReceiver.h"
#include "location/HeadingProvider.h"
#include "location/LocationProvider.h"
#include "power/BatteryMonitor.h"
#include "routing/RoutingService.h"
#include "sensors/CompassSensor.h"
#include "system/SystemController.h"

namespace {
// Valhalla routing server running on this device
const QUrl ValhallaUrl(QStringLiteral("http://127.0.0.1:8002"));
// Offline map style, see scripts/build-offline-map.sh
const QString MapStylePath = QStringLiteral("/dev/map-data/style/bright.json");
}

int main(int argc, char *argv[])
{
    // MapLibre renders with OpenGL
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    QGuiApplication app(argc, argv);
    // Where QSettings keeps the compass calibration: ~/.config/navigation/navigation.conf
    app.setOrganizationName(QStringLiteral("navigation"));
    app.setApplicationName(QStringLiteral("navigation"));

    LocationProvider locationProvider;
    RoutingService routingService(ValhallaUrl);

    // Direction of travel: the compass, corrected by the GPS course while driving
    CompassSensor compass;
    HeadingProvider headingProvider(&locationProvider, &compass);

    NavigationController controller(&locationProvider, &routingService, &headingProvider);

    // Routes sent from the phone over Bluetooth. Every message is answered
    // with an acknowledgement, so the phone knows whether the route was accepted.
    TripReceiver tripReceiver(&locationProvider, &routingService);
    BluetoothManager bluetooth;
    QObject::connect(&bluetooth, &BluetoothManager::messageReceived,
                     &tripReceiver, [&](const QByteArray &message) {
        QString error;
        QJsonObject ack { { "type", "ack" }, { "ok", tripReceiver.receive(message, &error) } };
        if (!error.isEmpty())
            ack.insert("error", error);
        bluetooth.sendMessage(QJsonDocument(ack).toJson(QJsonDocument::Compact));
    });

    SystemController systemController;

    // Turn the device off before the battery is over-discharged
    BatteryMonitor battery;
    QObject::connect(&battery, &BatteryMonitor::emptyReached,
                     &systemController, &SystemController::shutdown);

    QQmlApplicationEngine engine;
    engine.setInitialProperties({
        { "controller", QVariant::fromValue(&controller) },
        { "locationProvider", QVariant::fromValue(&locationProvider) },
        { "routingService", QVariant::fromValue(&routingService) },
        { "tripReceiver", QVariant::fromValue(&tripReceiver) },
        { "bluetooth", QVariant::fromValue(&bluetooth) },
        { "systemController", QVariant::fromValue(&systemController) },
        { "battery", QVariant::fromValue(&battery) },
        { "compass", QVariant::fromValue(&compass) },
        { "mapStyle", QUrl::fromLocalFile(QDir::homePath() + MapStylePath).toString() },
    });

    locationProvider.start();
    battery.start();
    compass.start();

    engine.loadFromModule("navigation", "Main");
    return app.exec();
}
