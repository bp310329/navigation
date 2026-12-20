import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Templates as T
import navigation

// Modal card with the application settings and the device shutdown
Popup {
    id: root

    required property SystemController systemController

    // TODO: not used by anything yet
    property alias debugMode: debugSwitch.checked

    // Shutting down takes a second tap, so it cannot be triggered by accident
    property bool confirmingShutdown: false

    modal: true
    dim: true
    padding: Theme.cardPadding
    anchors.centerIn: Overlay.overlay
    width: Math.min(parent.width - 2 * Theme.spacing, 680)

    onAboutToShow: {
        confirmingShutdown = false
        systemController.clearError()
    }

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
                text: qsTr("Settings")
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

        // Debug mode; the whole row toggles the switch
        T.Switch {
            id: debugSwitch
            Layout.fillWidth: true
            implicitHeight: Theme.touchTarget
            leftPadding: 20
            rightPadding: 20
            text: qsTr("Debug mode")

            contentItem: Text {
                text: debugSwitch.text
                color: Theme.textPrimary
                font.pixelSize: Theme.fontBody
                font.weight: Font.DemiBold
                verticalAlignment: Text.AlignVCenter
            }

            indicator: Rectangle {
                x: debugSwitch.width - width - debugSwitch.rightPadding
                y: (debugSwitch.height - height) / 2
                width: 76
                height: 44
                radius: height / 2
                color: debugSwitch.checked ? Theme.accent : Theme.disabled
                Behavior on color { ColorAnimation { duration: 120 } }

                Rectangle {
                    x: debugSwitch.checked ? parent.width - width - 5 : 5
                    anchors.verticalCenter: parent.verticalCenter
                    width: 34
                    height: 34
                    radius: height / 2
                    color: Theme.surface
                    Behavior on x { NumberAnimation { duration: 120 } }
                }
            }

            background: Rectangle {
                radius: 20
                color: debugSwitch.pressed ? Theme.surfacePressed : "transparent"
                border.color: Theme.outline
                border.width: 2
            }
        }

        // Shutdown
        PillButton {
            visible: !root.confirmingShutdown
            Layout.fillWidth: true
            text: qsTr("Shut down")
            iconPath: Icons.power
            color: Theme.danger
            pressedColor: Theme.dangerPressed
            onClicked: root.confirmingShutdown = true
        }

        Text {
            visible: root.confirmingShutdown
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: root.systemController.shuttingDown ? qsTr("Shutting down…")
                : root.systemController.errorString || qsTr("Shut down the device?")
            color: root.systemController.errorString ? Theme.danger : Theme.textPrimary
            font.pixelSize: Theme.fontBody
            font.weight: Font.DemiBold
        }

        RowLayout {
            visible: root.confirmingShutdown
            Layout.fillWidth: true
            spacing: 16

            PillButton {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                enabled: !root.systemController.shuttingDown
                primary: false
                text: qsTr("Cancel")
                onClicked: {
                    root.confirmingShutdown = false
                    root.systemController.clearError()
                }
            }

            PillButton {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                enabled: !root.systemController.shuttingDown
                text: qsTr("Shut down")
                color: Theme.danger
                pressedColor: Theme.dangerPressed
                onClicked: root.systemController.shutdown()
            }
        }
    }
}
