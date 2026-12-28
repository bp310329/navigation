pragma ComponentBehavior: Bound

import QtQuick
import QtLocation
import QtPositioning
import navigation

Item {
    id: root
    clip: true

    // Current device location, bound from LocationProvider by the parent
    property bool locationAvailable: false
    property geoCoordinate currentCoordinate

    readonly property bool hasLocation: locationAvailable && currentCoordinate.isValid
    property bool centeredOnLocation: false

    // Map keeps the current location centered until the user moves it
    property bool followingLocation: false

    // Height covered by floating UI at the bottom, kept free when fitting the route
    property real bottomInset: 0

    // Destination placed by tapping the map
    property geoCoordinate destinationCoordinate
    readonly property bool hasDestination: destinationCoordinate.isValid

    // Map style URL; read once, when the map is created
    required property string styleUrl

    // Calculated route geometry, bound from RoutingService by the parent
    property var routePath: []
    // Stops of the route in driving order: [{ name, coordinate, reached }].
    // Intermediate stops get numbered markers, the last one the destination pin.
    property var stops: []

    // Turn-by-turn guidance, bound from NavigationController by the parent.
    // While navigating the map follows the position rotated to `heading`,
    // and the traveled part of the route is drawn in gray.
    property bool navigating: false
    // Direction of travel; the map is turned to it only while navigating
    property real heading: 0
    property var traveledPath: []
    property var remainingPath: []

    readonly property real navigationZoom: 17
    readonly property real navigationTilt: 40

    function clearDestination() {
        destinationCoordinate = QtPositioning.coordinate()
    }

    function centerOnCurrentLocation() {
        if (!hasLocation)
            return
        if (navigating)
            map.zoomLevel = navigationZoom
        centeredOnLocation = true
        followingLocation = true
        updateCamera()
    }

    function updateCamera() {
        if (!hasLocation)
            return
        if (!navigating) {
            map.center = currentCoordinate
            return
        }
        // Driving direction points up, with the position in the lower part
        // of the screen so more of the road ahead is visible
        map.bearing = heading
        map.tilt = navigationTilt
        map.alignCoordinateToPoint(currentCoordinate,
                                   Qt.point(width / 2, height - bottomInset - 120))
    }

    // Zoom by `levels` keeping the map point under `position` in place; while
    // following the location, the location stays in place instead
    function zoomAround(position, levels) {
        const target = Math.max(map.minimumZoomLevel,
                                Math.min(map.maximumZoomLevel, Math.round(map.zoomLevel + levels)))
        zoomAnimation.stop()
        map.zoomAnchor = position
        map.zoomAnchorCoordinate = map.toCoordinate(position, false)
        map.animatedZoom = map.zoomLevel
        zoomAnimation.from = map.zoomLevel
        zoomAnimation.to = target
        zoomAnimation.start()
    }

    // Map turned by the user, away from north (not while navigating, where
    // it follows the direction of travel)
    readonly property real bearing: map.bearing
    readonly property bool rotated: !navigating && Math.abs(((map.bearing % 360) + 540) % 360 - 180) > 0.5

    function resetNorth() {
        northAnimation.from = ((map.bearing % 360) + 540) % 360 - 180
        northAnimation.start()
    }

    NumberAnimation {
        id: northAnimation
        target: map
        property: "bearing"
        to: 0
        duration: 300
        easing.type: Easing.OutCubic
    }

    function fitRoute() {
        followingLocation = false
        map.fitViewportToMapItems([routeLine])

        // Fit the route into the free area between the pin (top) and the
        // bottom panel instead of the whole map, plus a small margin
        const topInset = destinationPin.height
        const freeHeight = Math.max(1, height - bottomInset - topInset)
        map.zoomLevel -= Math.log2(height / freeHeight) + 0.2
        map.pan(0, (bottomInset - topInset) / 2)
    }

    // Center on the first fix, then leave the view to the user
    onHasLocationChanged: if (!centeredOnLocation) centerOnCurrentLocation()
    onCurrentCoordinateChanged: if (followingLocation) updateCamera()
    onHeadingChanged: if (followingLocation && navigating) updateCamera()

    onNavigatingChanged: {
        if (navigating) {
            map.zoomLevel = navigationZoom
            followingLocation = true
            updateCamera()
        } else {
            map.bearing = 0
            map.tilt = 0
            if (routePath.length > 1)
                fitRoute()
            else
                updateCamera()
        }
    }

    // Show the whole route once it arrives (but not when rerouting while navigating)
    onRoutePathChanged: if (routePath.length > 1 && !navigating) Qt.callLater(fitRoute)

    Plugin {
        id: mapPlugin
        name: "maplibre"

        PluginParameter {
            name: "maplibre.map.styles"
            value: root.styleUrl
        }
    }

    Map {
        id: map
        anchors.fill: parent

        plugin: mapPlugin
        zoomLevel: 12
        center: QtPositioning.coordinate(50.2312, 18.9688)

        property geoCoordinate startCentroid

        // Already traveled part of the route while navigating
        MapPolyline {
            visible: root.navigating && root.traveledPath.length > 1
            path: root.traveledPath
            line.width: 14
            line.color: Theme.routeTraveledCasing
        }
        MapPolyline {
            visible: root.navigating && root.traveledPath.length > 1
            path: root.traveledPath
            line.width: 9
            line.color: Theme.routeTraveled
        }

        // Route ahead (the whole route when not navigating): darker casing under the main line
        MapPolyline {
            visible: routeLine.visible
            path: routeLine.path
            line.width: 14
            line.color: Theme.accentPressed
        }
        MapPolyline {
            id: routeLine
            path: root.navigating ? root.remainingPath : root.routePath
            visible: path.length > 1
            line.width: 9
            line.color: Theme.accent
        }

        // Stops of the route; the last one is drawn as the destination pin
        MapItemView {
            model: root.stops

            delegate: MapQuickItem {
                id: stopMarker

                required property var modelData
                required property int index
                readonly property bool isFinal: index === root.stops.length - 1

                coordinate: modelData.coordinate
                z: isFinal ? 2 : 1
                anchorPoint.x: stopIcon.width / 2
                // Tip of the pin is at y = 22 of the 24x24 icon
                anchorPoint.y: isFinal ? stopIcon.height * 22 / 24 : stopIcon.height / 2

                sourceItem: Item {
                    id: stopIcon
                    width: stopMarker.isFinal ? 72 : 44
                    height: width

                    Icon {
                        visible: stopMarker.isFinal
                        anchors.fill: parent
                        path: Icons.place
                        size: parent.width
                        color: stopMarker.modelData.reached ? Theme.routeTraveledCasing : Theme.danger
                        strokeColor: "white"
                        strokeWidth: 1.2
                    }

                    Rectangle {
                        visible: !stopMarker.isFinal
                        anchors.fill: parent
                        radius: width / 2
                        color: stopMarker.modelData.reached ? Theme.routeTraveledCasing : Theme.accent
                        border.color: "white"
                        border.width: 4

                        Text {
                            anchors.centerIn: parent
                            text: stopMarker.index + 1
                            color: Theme.textOnAccent
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Bold
                        }
                    }
                }
            }
        }

        // Destination picked on the map, until a route to it exists
        MapQuickItem {
            id: destinationMarker
            visible: root.hasDestination && root.stops.length === 0
            coordinate: root.destinationCoordinate
            anchorPoint.x: destinationPin.width / 2
            // Tip of the pin is at y = 22 of the 24x24 icon
            anchorPoint.y: destinationPin.height * 22 / 24

            sourceItem: Icon {
                id: destinationPin
                path: Icons.place
                size: 72
                color: Theme.danger
                strokeColor: "white"
                strokeWidth: 1.2
            }
        }

        // Current location marker
        MapQuickItem {
            id: currentLocationMarker
            visible: root.hasLocation
            coordinate: root.currentCoordinate
            anchorPoint.x: locationMarker.width / 2
            anchorPoint.y: locationMarker.height / 2

            sourceItem: Item {
                id: locationMarker
                width: 72
                height: 72

                // Browsing: dot with a soft halo
                Rectangle {
                    visible: !root.navigating
                    anchors.fill: parent
                    radius: width / 2
                    color: Qt.alpha(Theme.accent, 0.18)

                    Rectangle {
                        anchors.centerIn: parent
                        width: 32
                        height: 32
                        radius: width / 2
                        color: Theme.accent
                        border.color: "white"
                        border.width: 4
                    }
                }

                // Navigating: arrow pointing in the direction of travel
                Icon {
                    visible: root.navigating
                    anchors.centerIn: parent
                    path: Icons.navigation
                    size: 64
                    color: Theme.accent
                    strokeColor: "white"
                    strokeWidth: 1.5
                    rotation: root.heading - map.bearing
                }
            }
        }

        // Tap / click to place the destination
        // One tap places the destination (not while navigating), two zoom in.
        // The single tap waits for the double-tap interval, so zooming in
        // does not also move the destination.
        TapHandler {
            id: tap
            onSingleTapped: (eventPoint) => {
                if (root.navigating)
                    return
                singleTapTimer.position = eventPoint.position
                singleTapTimer.restart()
            }
            onDoubleTapped: (eventPoint) => {
                singleTapTimer.stop()
                root.zoomAround(eventPoint.position, 1)
            }
        }

        Timer {
            id: singleTapTimer
            property point position
            interval: Application.styleHints.mouseDoubleClickInterval
            onTriggered: root.destinationCoordinate = map.toCoordinate(position, false)
        }

        // Pan with mouse drag or one finger; a quick swipe keeps the map
        // gliding for a moment
        DragHandler {
            id: drag
            target: null
            onActiveChanged: {
                if (active) {
                    flick.stop()
                    root.followingLocation = false
                } else {
                    flick.restart(centroid.velocity)
                }
            }
            onTranslationChanged: (delta) => map.pan(-delta.x, -delta.y)
        }

        property vector3d flickOffset
        onFlickOffsetChanged: if (flick.running) {
            map.pan(-(flickOffset.x - flick.lastOffset.x), -(flickOffset.y - flick.lastOffset.y))
            flick.lastOffset = flickOffset
        }

        Vector3dAnimation on flickOffset {
            id: flick
            property vector3d lastOffset
            from: Qt.vector3d(0, 0, 0)
            duration: 500
            easing.type: Easing.OutQuad

            function restart(velocity) {
                stop()
                // Too slow to be a swipe
                if (Math.hypot(velocity.x, velocity.y) < 300)
                    return
                map.flickOffset = Qt.vector3d(0, 0, 0)
                lastOffset = Qt.vector3d(0, 0, 0)
                to = Qt.vector3d(velocity.x / duration * 100, velocity.y / duration * 100, 0)
                start()
            }
        }

        // Zoom with mouse wheel, keeping the point under the cursor in place
        WheelHandler {
            id: wheel
            target: null
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: (event) => {
                const position = wheel.point.position
                const coordinate = map.toCoordinate(position, false)
                map.zoomLevel += event.angleDelta.y / 120
                map.alignCoordinateToPoint(coordinate, position)
            }
        }

        // Zoom and rotate with two fingers (touchscreen / touchpad pinch).
        // Turning starts only after a clear twist, so zooming does not turn
        // the map by accident, and it snaps to north when close.
        PinchHandler {
            id: pinch
            target: null
            grabPermissions: PointerHandler.TakeOverForbidden

            readonly property real twistThreshold: 15
            property real twist: 0
            property real startBearing: 0
            property bool rotating: false
            property real twistOffset: 0

            onActiveChanged: {
                if (active) {
                    flick.stop()
                    root.followingLocation = false
                    map.startCentroid = map.toCoordinate(pinch.centroid.position, false)
                    twist = 0
                    rotating = false
                    startBearing = map.bearing
                } else {
                    flick.restart(centroid.velocity)
                }
            }
            onScaleChanged: (delta) => {
                map.zoomLevel += Math.log2(delta)
                map.alignCoordinateToPoint(map.startCentroid, pinch.centroid.position)
            }
            onRotationChanged: (delta) => {
                twist += delta
                if (!rotating) {
                    if (Math.abs(twist) < twistThreshold)
                        return
                    rotating = true
                    twistOffset = twist > 0 ? twistThreshold : -twistThreshold
                }
                const bearing = startBearing - (twist - twistOffset)
                const fromNorth = ((bearing % 360) + 540) % 360 - 180
                map.bearing = Math.abs(fromNorth) < 5 ? 0 : bearing
                map.alignCoordinateToPoint(map.startCentroid, pinch.centroid.position)
            }
        }

        // Smooth zoom for double tap and the zoom shortcuts
        property real animatedZoom
        property point zoomAnchor
        property geoCoordinate zoomAnchorCoordinate
        onAnimatedZoomChanged: if (zoomAnimation.running) {
            map.zoomLevel = animatedZoom
            if (root.followingLocation)
                root.updateCamera()
            else
                map.alignCoordinateToPoint(zoomAnchorCoordinate, zoomAnchor)
        }
        NumberAnimation {
            id: zoomAnimation
            target: map
            property: "animatedZoom"
            duration: 250
            easing.type: Easing.OutCubic
        }

        // Keyboard zoom (Ctrl + / Ctrl -)
        Shortcut {
            enabled: map.zoomLevel < map.maximumZoomLevel
            sequences: [StandardKey.ZoomIn]
            onActivated: root.zoomAround(Qt.point(map.width / 2, map.height / 2), 1)
        }
        Shortcut {
            enabled: map.zoomLevel > map.minimumZoomLevel
            sequences: [StandardKey.ZoomOut]
            onActivated: root.zoomAround(Qt.point(map.width / 2, map.height / 2), -1)
        }
    }
}
