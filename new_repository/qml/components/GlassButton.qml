import QtQuick 2.12
import MasiChat 1.0

Item {
    id: root

    property string iconSource: ""
    property int iconSize: 18
    property int buttonSize: 40
    property bool circular: true
    property int cornerRadius: Theme.radiusButton
    property string tooltipText: ""

    signal clicked()

    implicitWidth: buttonSize
    implicitHeight: buttonSize

    Rectangle {
        id: bg
        anchors.fill: parent
        radius: root.circular ? width / 2 : root.cornerRadius
        color: mouseArea.pressed
               ? Qt.rgba(1, 1, 1, 0.14)
               : (mouseArea.containsMouse ? Theme.glassFillHover : Theme.glassFill)
        border.width: 1
        border.color: mouseArea.containsMouse ? Qt.rgba(1, 1, 1, 0.18) : Theme.glassBorder

        scale: mouseArea.pressed ? 0.93 : 1.0

        Behavior on color {
            ColorAnimation { duration: Theme.animFast }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic }
        }

        AppIcon {
            anchors.centerIn: parent
            source: root.iconSource
            iconSize: root.iconSize
        }
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
