import QtQuick
import QtQuick.Layouts
import navigation

// Floating notice shown while there is no GPS fix
Card {
    id: root

    // There was a fix before, as opposed to still waiting for the first one
    property bool signalLost: false

    implicitWidth: content.implicitWidth + 2 * Theme.cardPadding
    implicitHeight: Theme.touchTarget

    RowLayout {
        id: content
        anchors.centerIn: parent
        spacing: 16

        Icon {
            path: root.signalLost ? Icons.gpsOff : Icons.myLocation
            size: Theme.iconMedium
            color: root.signalLost ? Theme.danger : Theme.accent
        }

        Text {
            text: root.signalLost ? qsTr("GPS signal lost")
                                  : qsTr("Searching for GPS signal…")
            color: Theme.textPrimary
            font.pixelSize: Theme.fontButton
            font.weight: Font.DemiBold
        }
    }
}
