import QtQuick
import QtQuick.Controls
import navigation

ApplicationWindow {
    id: window
    // 7" touchscreen resolution
    width: 1280
    height: 720
    visible: true
    title: qsTr("Navigation")
    color: Theme.chrome

    required property NavigationController controller
    required property LocationProvider locationProvider
    required property RoutingService routingService
    required property TripReceiver tripReceiver
    required property BluetoothManager bluetooth
    required property SystemController systemController
    required property BatteryMonitor battery
    required property HeadingProvider headingProvider
    // Null when there is no compass, e.g. when simulating
    required property CompassSensor compass
    // URL of the map style, online or a local file
    required property string mapStyle

    readonly property bool navigationVisible: controller.navigating

    // Why the last route from the phone was rejected; cleared by the next one
    property string tripError

    // The bottom card currently on screen
    readonly property Item bottomPanel: navigationVisible ? tripSummary : routePanel

    StatusBar {
        id: statusBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        z: 1

        bluetoothState: window.bluetooth.state
        bluetoothDeviceName: window.bluetooth.deviceName
        onBluetoothClicked: bluetoothDialog.open()
        onSettingsClicked: settingsDialog.open()
        batteryAvailable: window.battery.available
        batteryLevel: window.battery.level
        batteryVoltage: window.battery.voltage
    }

    BluetoothDialog {
        id: bluetoothDialog
        bluetooth: window.bluetooth
    }

    SettingsDialog {
        id: settingsDialog
        systemController: window.systemController
        compass: window.compass
    }

    MapView {
        id: mapView
        styleUrl: window.mapStyle
        anchors.top: statusBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        // Keep the fitted route clear of the floating bottom panel
        bottomInset: window.bottomPanel.height + 2 * Theme.spacing

        locationAvailable: window.locationProvider.locationAvailable
        currentCoordinate: window.locationProvider.position.coordinate
        routePath: window.routingService.path
        // While navigating, the whole trip with the reached stops marked
        stops: window.navigationVisible ? window.controller.stops
                                        : window.routingService.stops

        navigating: window.controller.navigating
        heading: window.headingProvider.available ? window.headingProvider.heading
                                                  : window.controller.heading
        traveledPath: window.controller.traveledPath
        remainingPath: window.controller.remainingPath

        // A new destination invalidates the old route
        onDestinationCoordinateChanged: window.routingService.clearRoute()
    }

    // A route from the phone replaces the destination picked on the map;
    // the connection dialog gets out of the way so the route can be started
    Connections {
        target: window.tripReceiver
        function onTripReceived() {
            window.tripError = ""
            mapView.clearDestination()
            bluetoothDialog.close()
        }
        // Shown in the route panel, so a rejected route does not go unnoticed
        function onTripRejected(reason) {
            window.tripError = qsTr("Route from the phone rejected: %1").arg(reason)
            bluetoothDialog.close()
        }
    }

    // --- Browsing: pick a destination or wait for a route from the phone ---

    RoutePanel {
        id: routePanel
        visible: !window.navigationVisible
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: Theme.spacing
        width: Math.min(parent.width - 2 * Theme.spacing, 800)

        hasDestination: mapView.hasDestination
        destinationCoordinate: mapView.destinationCoordinate
        hasRoute: window.routingService.path.length > 1
        busy: window.routingService.busy
        errorString: window.routingService.errorString || window.tripError
        canCreateRoute: mapView.hasLocation
        routeLength: window.routingService.routeLength
        routeTime: window.routingService.routeTime
        phoneName: window.bluetooth.state === BluetoothManager.Connected
                   ? window.bluetooth.deviceName : ""

        onStartRouteClicked: window.controller.startNavigation()
        onCreateRouteClicked: window.routingService.calculateRoute(
                                  mapView.currentCoordinate,
                                  mapView.destinationCoordinate)
        onClearClicked: {
            window.tripError = ""
            mapView.clearDestination()
            window.routingService.clearRoute()
        }
    }

    // --- Navigating ---

    ManeuverBanner {
        id: maneuverBanner
        visible: window.navigationVisible
        anchors.top: statusBar.bottom
        anchors.left: parent.left
        anchors.margins: Theme.spacing
        width: Math.min(parent.width - 2 * Theme.spacing, 480)

        maneuverType: window.controller.maneuverType
        distanceToManeuver: window.controller.distanceToManeuver
        instruction: window.controller.instruction
        thenManeuverType: window.controller.thenManeuverType
        rerouting: window.controller.rerouting
    }

    TripSummary {
        id: tripSummary
        visible: window.navigationVisible
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: Theme.spacing
        width: Math.min(parent.width - 2 * Theme.spacing, 560)

        remainingDistance: window.controller.remainingDistance
        remainingSeconds: window.controller.remainingSeconds
        stopCount: window.controller.stopCount
        nextStopIndex: window.controller.nextStopIndex
        nextStopName: window.controller.nextStopName
        distanceToNextStop: window.controller.distanceToNextStop
        secondsToNextStop: window.controller.secondsToNextStop

        onEndClicked: window.controller.stopNavigation()
    }

    // --- GPS status ---

    GpsBanner {
        visible: !window.locationProvider.locationAvailable
        // Centered at the top, or below the maneuver banner while navigating
        x: window.navigationVisible ? maneuverBanner.x : (parent.width - width) / 2
        y: (window.navigationVisible ? maneuverBanner.y + maneuverBanner.height
                                     : statusBar.height) + Theme.spacing

        // The last known position stays valid after the signal is lost
        signalLost: window.locationProvider.position.valid
    }

    // --- Floating map buttons ---

    // Turns the map back to north up; shown only when it is turned
    FloatingButton {
        anchors.right: parent.right
        anchors.bottom: myLocationButton.top
        anchors.rightMargin: Theme.spacing
        anchors.bottomMargin: Theme.spacing
        visible: mapView.rotated
        iconPath: Icons.navigation
        iconColor: Theme.danger
        iconRotation: -mapView.bearing
        onClicked: mapView.resetNorth()
    }

    FloatingButton {
        id: myLocationButton
        anchors.right: parent.right
        anchors.bottom: window.bottomPanel.top
        anchors.margins: Theme.spacing
        iconPath: Icons.myLocation
        iconColor: mapView.followingLocation ? Theme.accent : Theme.textSecondary
        enabled: mapView.hasLocation
        onClicked: mapView.centerOnCurrentLocation()
    }

    // --- Shutting down ---

    // Covers everything, so nothing is used while the system stops the app
    Rectangle {
        anchors.fill: parent
        visible: window.systemController.shuttingDown || window.battery.empty
        z: 100
        color: Qt.alpha(Theme.chrome, 0.92)

        MouseArea {
            anchors.fill: parent
        }

        Column {
            anchors.centerIn: parent
            spacing: 16

            Icon {
                anchors.horizontalCenter: parent.horizontalCenter
                path: Icons.power
                size: Theme.iconManeuver
                color: window.battery.empty ? Theme.danger : Theme.textOnDark
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: window.battery.empty ? qsTr("Battery empty, shutting down…")
                                           : qsTr("Shutting down…")
                color: Theme.textOnDark
                font.pixelSize: Theme.fontTitle
                font.weight: Font.DemiBold
            }
        }
    }
}
