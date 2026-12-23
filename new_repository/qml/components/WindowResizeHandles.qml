import QtQuick 2.12
import QtQuick.Window 2.12

Item {
    id: root
    anchors.fill: parent
    z: 999

    property var targetWindow: null
    readonly property int edgeSize: 8
    readonly property int cornerSize: 14

    visible: targetWindow !== null
             && Qt.platform.os !== "android"
             && Qt.platform.os !== "ios"
             && targetWindow.visibility !== Window.Maximized

    // Left edge
    MouseArea {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: root.cornerSize
        anchors.bottomMargin: root.cornerSize
        width: root.edgeSize
        cursorShape: Qt.SizeHorCursor
        property real pressX: 0
        onPressed: pressX = mouse.x
        onPositionChanged: {
            if (!pressed || !root.targetWindow) return
            var dx = mouse.x - pressX
            var newW = root.targetWindow.width - dx
            if (newW >= root.targetWindow.minimumWidth) {
                root.targetWindow.x += dx
                root.targetWindow.width = newW
            }
        }
    }

    // Right edge
    MouseArea {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: root.cornerSize
        anchors.bottomMargin: root.cornerSize
        width: root.edgeSize
        cursorShape: Qt.SizeHorCursor
        property real pressX: 0
        onPressed: pressX = mouse.x
        onPositionChanged: {
            if (!pressed || !root.targetWindow) return
            root.targetWindow.width = Math.max(root.targetWindow.minimumWidth, root.targetWindow.width + (mouse.x - pressX))
        }
    }

    // Top edge
    MouseArea {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.cornerSize
        anchors.rightMargin: root.cornerSize
        height: root.edgeSize
        cursorShape: Qt.SizeVerCursor
        property real pressY: 0
        onPressed: pressY = mouse.y
        onPositionChanged: {
            if (!pressed || !root.targetWindow) return
            var dy = mouse.y - pressY
            var newH = root.targetWindow.height - dy
            if (newH >= root.targetWindow.minimumHeight) {
                root.targetWindow.y += dy
                root.targetWindow.height = newH
            }
        }
    }

    // Bottom edge
    MouseArea {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.cornerSize
        anchors.rightMargin: root.cornerSize
        height: root.edgeSize
        cursorShape: Qt.SizeVerCursor
        property real pressY: 0
        onPressed: pressY = mouse.y
        onPositionChanged: {
            if (!pressed || !root.targetWindow) return
            root.targetWindow.height = Math.max(root.targetWindow.minimumHeight, root.targetWindow.height + (mouse.y - pressY))
        }
    }

    // Top-Left corner
    MouseArea {
        anchors.left: parent.left
        anchors.top: parent.top
        width: root.cornerSize
        height: root.cornerSize
        cursorShape: Qt.SizeFDiagCursor
        property point pressPos: Qt.point(0, 0)
        onPressed: pressPos = Qt.point(mouse.x, mouse.y)
        onPositionChanged: {
            if (!pressed || !root.targetWindow) return
            var dx = mouse.x - pressPos.x
            var dy = mouse.y - pressPos.y
            var newW = root.targetWindow.width - dx
            var newH = root.targetWindow.height - dy
            if (newW >= root.targetWindow.minimumWidth) {
                root.targetWindow.x += dx
                root.targetWindow.width = newW
            }
            if (newH >= root.targetWindow.minimumHeight) {
                root.targetWindow.y += dy
                root.targetWindow.height = newH
            }
        }
    }

    // Top-Right corner
    MouseArea {
        anchors.right: parent.right
        anchors.top: parent.top
        width: root.cornerSize
        height: root.cornerSize
        cursorShape: Qt.SizeBDiagCursor
        property point pressPos: Qt.point(0, 0)
        onPressed: pressPos = Qt.point(mouse.x, mouse.y)
        onPositionChanged: {
            if (!pressed || !root.targetWindow) return
            var dx = mouse.x - pressPos.x
            var dy = mouse.y - pressPos.y
            root.targetWindow.width = Math.max(root.targetWindow.minimumWidth, root.targetWindow.width + dx)
            var newH = root.targetWindow.height - dy
            if (newH >= root.targetWindow.minimumHeight) {
                root.targetWindow.y += dy
                root.targetWindow.height = newH
            }
        }
    }

    // Bottom-Left corner
    MouseArea {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        width: root.cornerSize
        height: root.cornerSize
        cursorShape: Qt.SizeBDiagCursor
        property point pressPos: Qt.point(0, 0)
        onPressed: pressPos = Qt.point(mouse.x, mouse.y)
        onPositionChanged: {
            if (!pressed || !root.targetWindow) return
            var dx = mouse.x - pressPos.x
            var dy = mouse.y - pressPos.y
            var newW = root.targetWindow.width - dx
            if (newW >= root.targetWindow.minimumWidth) {
                root.targetWindow.x += dx
                root.targetWindow.width = newW
            }
            root.targetWindow.height = Math.max(root.targetWindow.minimumHeight, root.targetWindow.height + dy)
        }
    }

    // Bottom-Right corner
    MouseArea {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: root.cornerSize
        height: root.cornerSize
        cursorShape: Qt.SizeFDiagCursor
        property point pressPos: Qt.point(0, 0)
        onPressed: pressPos = Qt.point(mouse.x, mouse.y)
        onPositionChanged: {
            if (!pressed || !root.targetWindow) return
            root.targetWindow.width = Math.max(root.targetWindow.minimumWidth, root.targetWindow.width + (mouse.x - pressPos.x))
            root.targetWindow.height = Math.max(root.targetWindow.minimumHeight, root.targetWindow.height + (mouse.y - pressPos.y))
        }
    }
}
