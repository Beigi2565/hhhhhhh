import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.12
import QtQuick.Window 2.12
import MasiChat 1.0
import "../components"

Item {
    id: root

    property bool showMenuButton: true
    property bool isDesktop: false
    property bool sidebarOpen: false
    property var targetWindow: null
    property bool showWindowControls: Qt.platform.os !== "android" && Qt.platform.os !== "ios"

    signal menuClicked()
    signal newChatClicked()
    signal settingsClicked()

    implicitHeight: 60

    // Drag & double-click to maximize for frameless Desktop window
    MouseArea {
        anchors.fill: parent
        enabled: root.showWindowControls && root.targetWindow !== null
        property point pressPos: Qt.point(0, 0)

        onPressed: {
            pressPos = Qt.point(mouse.x, mouse.y)
        }
        onPositionChanged: {
            if (pressed && root.targetWindow && root.targetWindow.visibility !== Window.Maximized) {
                root.targetWindow.x += (mouse.x - pressPos.x)
                root.targetWindow.y += (mouse.y - pressPos.y)
            }
        }
        onDoubleClicked: {
            if (root.targetWindow) {
                if (root.targetWindow.visibility === Window.Maximized)
                    root.targetWindow.showNormal()
                else
                    root.targetWindow.showMaximized()
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.spacingMd
        anchors.rightMargin: Theme.spacingMd
        spacing: Theme.spacingSm

        // Left button: hamburger on mobile/tablet, sidebar-toggle on desktop
        GlassButton {
            visible: root.showMenuButton
            iconSource: root.isDesktop ? "sidebar-toggle.svg" : "menu.svg"
            iconSize: 18
            buttonSize: 38
            onClicked: root.menuClicked()
        }

        Item {
            visible: !root.showMenuButton
            width: 38
            height: 38
        }

        Item { Layout.fillWidth: true }

        // Minimalist centered title: "Masi"
        Text {
            text: "Masi"
            color: Theme.headerTitle
            font.family: Theme.fontFamily
            font.pixelSize: 15
            font.weight: Font.Medium
            font.letterSpacing: 0.4
            Layout.alignment: Qt.AlignCenter
        }

        Item { Layout.fillWidth: true }

        // Right button: More options (⋮)
        GlassButton {
            id: moreBtn
            iconSource: "more-vertical.svg"
            iconSize: 18
            buttonSize: 38
            onClicked: optionsMenu.open()

            Menu {
                id: optionsMenu
                y: moreBtn.height + 6
                x: -width + moreBtn.width

                background: Rectangle {
                    implicitWidth: 168
                    color: "#112024"
                    radius: 14
                    border.width: 1
                    border.color: Theme.glassBorder
                }

                MenuItem {
                    text: "New Chat"
                    onTriggered: root.newChatClicked()

                    contentItem: Text {
                        text: parent.text
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 10
                    }

                    background: Rectangle {
                        radius: 8
                        color: parent.highlighted ? Theme.sidebarItemHover : "transparent"
                    }
                }

                MenuItem {
                    text: "Settings"
                    onTriggered: root.settingsClicked()

                    contentItem: Text {
                        text: parent.text
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 10
                    }

                    background: Rectangle {
                        radius: 8
                        color: parent.highlighted ? Theme.sidebarItemHover : "transparent"
                    }
                }
            }
        }

        // Minimalist Desktop Window Controls (Minimize, Maximize, Close)
        Row {
            visible: root.showWindowControls && root.targetWindow !== null
            spacing: 6
            Layout.leftMargin: 4

            // Minimize
            Rectangle {
                width: 28; height: 28; radius: 14
                color: minMouse.containsMouse ? Theme.glassFillHover : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: "—"
                    color: Theme.textSecondary
                    font.pixelSize: 11
                }
                MouseArea {
                    id: minMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.targetWindow.showMinimized()
                }
            }

            // Maximize / Restore
            Rectangle {
                width: 28; height: 28; radius: 14
                color: maxMouse.containsMouse ? Theme.glassFillHover : "transparent"
                Rectangle {
                    anchors.centerIn: parent
                    width: 10; height: 10
                    radius: 2
                    color: "transparent"
                    border.width: 1.3
                    border.color: Theme.textSecondary
                }
                MouseArea {
                    id: maxMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (root.targetWindow.visibility === Window.Maximized)
                            root.targetWindow.showNormal()
                        else
                            root.targetWindow.showMaximized()
                    }
                }
            }

            // Close
            Rectangle {
                width: 28; height: 28; radius: 14
                color: closeMouse.containsMouse ? Qt.rgba(0.92, 0.30, 0.30, 0.75) : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: "✕"
                    color: closeMouse.containsMouse ? "#FFFFFF" : Theme.textSecondary
                    font.pixelSize: 12
                }
                MouseArea {
                    id: closeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.targetWindow.close()
                }
            }
        }
    }
}
