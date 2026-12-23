import QtQuick 2.12
import QtQuick.Layouts 1.12
import MasiChat 1.0

RowLayout {
    id: root
    spacing: Theme.spacingSm

    property bool running: true

    // Agent orb avatar aligned like the reference image
    AppIcon {
        source: "masi-orb.svg"
        iconSize: 28
        Layout.alignment: Qt.AlignVCenter
    }

    Row {
        spacing: 6
        Layout.alignment: Qt.AlignVCenter

        Repeater {
            model: 4
            delegate: Rectangle {
                id: dot
                property int dotIndex: index
                width: 8 - dotIndex * 0.7
                height: width
                radius: width / 2
                color: Theme.accent
                opacity: 0.25

                SequentialAnimation on opacity {
                    running: root.running && root.visible
                    loops: Animation.Infinite
                    PauseAnimation { duration: dot.dotIndex * 140 }
                    NumberAnimation {
                        from: 0.25
                        to: 1.0
                        duration: 420
                        easing.type: Easing.InOutSine
                    }
                    NumberAnimation {
                        from: 1.0
                        to: 0.25
                        duration: 420
                        easing.type: Easing.InOutSine
                    }
                    PauseAnimation { duration: (3 - dot.index) * 140 }
                }
            }
        }
    }
}
