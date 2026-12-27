import QtQuick
import QtQuick.Layouts
import navigation

// Thin bar at the top: Bluetooth status on the left (tap to see or end the
// connection), clock, battery and the settings button on the right
Rectangle {
    id: root

    property int bluetoothState: BluetoothManager.Unavailable
    property string bluetoothDeviceName
    property bool batteryAvailable: false
    property int batteryLevel: 0
    property real batteryVoltage: 0

    signal bluetoothClicked()
    signal settingsClicked()

    readonly property bool bluetoothConnected: bluetoothState === BluetoothManager.Connected

    implicitHeight: Theme.statusBarHeight
    color: Theme.chrome

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 12

        // Bluetooth status, tappable
        Rectangle {
            Layout.fillHeight: true
            Layout.topMargin: 6
            Layout.bottomMargin: 6
            implicitWidth: bluetoothRow.implicitWidth + 24
            radius: height / 2
            color: bluetoothArea.pressed ? Qt.alpha(Theme.textOnDark, 0.16) : "transparent"

            Row {
                id: bluetoothRow
                anchors.centerIn: parent
                spacing: 10

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    path: root.bluetoothState === BluetoothManager.Unavailable
                          ? Icons.bluetoothDisabled : Icons.bluetooth
                    size: Theme.iconSmall
                    color: root.bluetoothConnected ? Theme.accentOnDark : Theme.textOnDarkMuted
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.bluetoothConnected
                          ? (root.bluetoothDeviceName || qsTr("Connected"))
                          : root.bluetoothState === BluetoothManager.Unavailable
                            ? qsTr("Bluetooth off")
                            : qsTr("Not connected")
                    color: root.bluetoothConnected ? Theme.textOnDark : Theme.textOnDarkMuted
                    font.pixelSize: Theme.fontSmall
                }
            }

            MouseArea {
                id: bluetoothArea
                anchors.fill: parent
                onClicked: root.bluetoothClicked()
            }
        }

        Item { Layout.fillWidth: true }

        Text {
            id: clock
            text: Qt.formatTime(new Date(), "HH:mm")
            color: Theme.textOnDark
            font.pixelSize: Theme.fontBody
            font.weight: Font.DemiBold

            Timer {
                interval: 1000
                running: true
                repeat: true
                onTriggered: clock.text = Qt.formatTime(new Date(), "HH:mm")
            }
        }

        Item { implicitWidth: 8 }

        Text {
            visible: root.batteryAvailable
            text: qsTr("%1 V").arg(root.batteryVoltage.toFixed(2))
            color: Theme.textOnDarkMuted
            font.pixelSize: Theme.fontSmall
        }

        Text {
            visible: root.batteryAvailable
            text: root.batteryLevel + "%"
            color: Theme.textOnDark
            font.pixelSize: Theme.fontSmall
        }

        BatteryIndicator {
            visible: root.batteryAvailable
            level: root.batteryLevel
        }

        // Settings button
        Rectangle {
            Layout.fillHeight: true
            Layout.topMargin: 6
            Layout.bottomMargin: 6
            implicitWidth: Theme.touchTarget
            radius: height / 2
            color: settingsArea.pressed ? Qt.alpha(Theme.textOnDark, 0.16) : "transparent"

            Icon {
                anchors.centerIn: parent
                path: Icons.settings
                size: Theme.iconSmall
                color: Theme.textOnDark
            }

            MouseArea {
                id: settingsArea
                anchors.fill: parent
                // Reach the screen edges, the bar is lower than a touch target
                anchors.topMargin: -6
                anchors.bottomMargin: -6
                anchors.rightMargin: -8
                onClicked: root.settingsClicked()
            }
        }
    }
}
