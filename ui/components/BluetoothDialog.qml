import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import navigation

// Modal card for the phone connection. The phone connects to this device;
// the card shows the connected phone and lets the user disconnect it.
Popup {
    id: root

    required property BluetoothManager bluetooth

    readonly property int connectionState: bluetooth.state
    readonly property bool connected: connectionState === BluetoothManager.Connected
    readonly property bool unavailable: connectionState === BluetoothManager.Unavailable

    modal: true
    dim: true
    padding: Theme.cardPadding
    anchors.centerIn: Overlay.overlay
    width: Math.min(parent.width - 2 * Theme.spacing, 680)

    Overlay.modal: Rectangle {
        color: Qt.alpha("#000000", 0.45)
    }

    background: Rectangle {
        radius: Theme.cardRadius
        color: Theme.surface
    }

    contentItem: ColumnLayout {
        spacing: 16

        // Header
        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            Text {
                Layout.fillWidth: true
                text: qsTr("Phone connection")
                color: Theme.textPrimary
                font.pixelSize: Theme.fontTitle
                font.weight: Font.DemiBold
            }

            PillButton {
                primary: false
                iconPath: Icons.close
                onClicked: root.close()
            }
        }

        // Connection state
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: statusRow.implicitHeight + 2 * 16
            radius: 20
            color: root.unavailable ? Theme.dangerSoft : Theme.accentSoft

            RowLayout {
                id: statusRow
                anchors.fill: parent
                anchors.margins: 16
                anchors.leftMargin: 20
                spacing: 16

                Icon {
                    path: root.connected ? Icons.smartphone
                        : root.unavailable ? Icons.bluetoothDisabled
                        : Icons.bluetooth
                    size: Theme.iconMedium
                    color: root.unavailable ? Theme.danger : Theme.accent
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        Layout.fillWidth: true
                        text: root.connected ? root.bluetooth.deviceName
                            : root.unavailable ? qsTr("Bluetooth unavailable")
                            : qsTr("No phone connected")
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontBody
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    Text {
                        Layout.fillWidth: true
                        text: root.connected ? qsTr("Connected · waiting for a route from the phone")
                            : root.unavailable ? root.bluetooth.errorString
                            : qsTr("Connect to “%1” in the navigation app on the phone")
                                  .arg(root.bluetooth.localName)
                        color: root.unavailable ? Theme.danger : Theme.textSecondary
                        font.pixelSize: Theme.fontSmall
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                }

                PillButton {
                    visible: root.connected
                    primary: false
                    text: qsTr("Disconnect")
                    onClicked: root.bluetooth.disconnectFromDevice()
                }
            }
        }
    }
}
