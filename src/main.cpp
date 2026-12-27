#include <QCommandLineParser>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

#include <memory>

#include "bluetooth/BluetoothManager.h"
#include "controller/NavigationController.h"
#include "controller/TripReceiver.h"
#include "location/DummyPositionSource.h"
#include "location/KeyboardDriver.h"
#include "location/LocationProvider.h"
#include "location/SerialGpsSource.h"
#include "power/BatteryMonitor.h"
#include "location/HeadingProvider.h"
#include "routing/RoutingService.h"
#include "sensors/CompassSensor.h"
#include "system/SystemController.h"

int main(int argc, char *argv[])
{
    // MapLibre is built with the OpenGL backend; Qt defaults to Direct3D on Windows.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    QGuiApplication app(argc, argv);
    // Where QSettings keeps the compass calibration: ~/.config/navigation/navigation.conf
    app.setOrganizationName(QStringLiteral("navigation"));
    app.setApplicationName(QStringLiteral("navigation"));

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption tripOption(
        QStringLiteral("trip"),
        QStringLiteral("Testing: load a route with stops from a JSON file, as if sent from the phone."),
        QStringLiteral("file"));
    const QCommandLineOption simulateOption("simulate",
        "Use a simulated position driven with WASD / arrow keys instead of the GPS.");
    const QCommandLineOption gpsPortOption("gps-port",
        "Serial port of the GPS receiver.", "port", "/dev/serial0");
    parser.addOptions({ tripOption, simulateOption, gpsPortOption });
    parser.process(app);

    QQmlApplicationEngine engine;

    std::unique_ptr<QGeoPositionInfoSource> positionSource;
    DummyPositionSource *dummySource = nullptr; // set only when simulating
    if (parser.isSet(simulateOption)) {
        dummySource = new DummyPositionSource(QGeoCoordinate(50.2312, 18.9688));
        positionSource.reset(dummySource);
    } else {
        positionSource = std::make_unique<SerialGpsSource>(parser.value(gpsPortOption));
    }

    LocationProvider locationProvider(positionSource.get());

    // Valhalla routing server: NAV_VALHALLA_URL environment variable, or the
    // per-device default set at configure time (see CMakeUserPresets.json)
    const QString valhallaUrl = qEnvironmentVariable("NAV_VALHALLA_URL",
                                                     QStringLiteral(NAV_DEFAULT_VALHALLA_URL));
    RoutingService routingService{QUrl(valhallaUrl)};

    // Map style: NAV_MAP_STYLE environment variable, or the per-device default.
    // A local path is used for the offline map (see scripts/build-offline-map.sh).
    const QString mapStyleSetting = qEnvironmentVariable("NAV_MAP_STYLE",
                                                         QStringLiteral(NAV_DEFAULT_MAP_STYLE));
    const QUrl mapStyle = QUrl::fromUserInput(mapStyleSetting, QString(), QUrl::AssumeLocalFile);

    // Direction of travel: the compass, corrected by the GPS course while
    // driving. Not when simulating: the simulated course is driven by keys.
    std::unique_ptr<CompassSensor> compass;
    if (!dummySource)
        compass = std::make_unique<CompassSensor>();
    HeadingProvider headingProvider(&locationProvider, compass.get());

    NavigationController controller(&locationProvider, &routingService);
    controller.setHeadingProvider(&headingProvider);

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

    // Testing: drive the dummy position with WASD / arrow keys (Shift = faster).
    // When navigation starts, the simulated car is turned to face along the route.
    std::unique_ptr<KeyboardDriver> keyboardDriver;
    if (dummySource) {
        keyboardDriver = std::make_unique<KeyboardDriver>(dummySource);
        app.installEventFilter(keyboardDriver.get());
        QObject::connect(&controller, &NavigationController::navigatingChanged,
                         keyboardDriver.get(), [&](bool navigating) {
            if (navigating)
                keyboardDriver->setHeading(controller.heading());
        });
    }

    engine.setInitialProperties({
        { "controller", QVariant::fromValue(&controller) },
        { "locationProvider", QVariant::fromValue(&locationProvider) },
        { "routingService", QVariant::fromValue(&routingService) },
        { "tripReceiver", QVariant::fromValue(&tripReceiver) },
        { "bluetooth", QVariant::fromValue(&bluetooth) },
        { "systemController", QVariant::fromValue(&systemController) },
        { "battery", QVariant::fromValue(&battery) },
        { "headingProvider", QVariant::fromValue(&headingProvider) },
        { "compass", QVariant::fromValue(compass.get()) },
        { "mapStyle", mapStyle.toString() },
    });

    locationProvider.start();
    battery.start();
    if (compass)
        compass->start();

    engine.loadFromModule("navigation", "Main");

    if (parser.isSet(tripOption)) {
        QFile tripFile(parser.value(tripOption));
        if (tripFile.open(QIODevice::ReadOnly))
            tripReceiver.receive(tripFile.readAll());
        else
            qWarning() << "Cannot open trip file" << tripFile.fileName() << tripFile.errorString();
    }

    return app.exec();
}
