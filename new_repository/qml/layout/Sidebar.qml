import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.12
import MasiChat 1.0
import "../components"

Rectangle {
    id: root
    color: Theme.sidebarBg

    property bool showCollapseButton: false
    signal collapseClicked()
    signal conversationSelected(int index)
    signal newChatClicked()

    // Subtle right divider
    Rectangle {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: Qt.rgba(1, 1, 1, 0.06)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 12

        // Top bar inside sidebar
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            AppIcon {
                source: "masi-orb.svg"
                iconSize: 24
            }

            Text {
                text: "Masi"
                color: Theme.headerTitle
                font.family: Theme.fontFamily
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }

            GlassButton {
                iconSource: "new-chat.svg"
                iconSize: 16
                buttonSize: 34
                circular: false
                cornerRadius: 10
                onClicked: root.newChatClicked()
            }

            GlassButton {
                visible: root.showCollapseButton
                iconSource: "sidebar-toggle.svg"
                iconSize: 16
                buttonSize: 34
                circular: false
                cornerRadius: 10
                onClicked: root.collapseClicked()
            }
        }

        // Section label
        Text {
            text: "RECENT"
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: 11
            font.weight: Font.DemiBold
            font.letterSpacing: 1.0
            Layout.leftMargin: 6
            Layout.topMargin: 4
        }

        // Conversation list
        ListView {
            id: convList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 4
            model: ChatController.conversations

            delegate: Rectangle {
                id: itemBg
                property int convIndex: index
                property string convTitle: modelData

                readonly property bool isActive: convIndex === ChatController.activeConversationIndex

                width: convList.width
                height: 40
                radius: 10
                color: isActive
                       ? Theme.sidebarItemActive
                       : (itemMouse.containsMouse ? Theme.sidebarItemHover : "transparent")

                Behavior on color {
                    ColorAnimation { duration: Theme.animFast }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 10

                    AppIcon {
                        source: "chat.svg"
                        iconSize: 15
                        opacity: itemBg.isActive ? 1.0 : 0.65
                    }

                    Text {
                        text: modelData
                        color: itemBg.isActive ? Theme.textPrimary : Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                MouseArea {
                    id: itemMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        ChatController.selectConversation(index)
                        root.conversationSelected(index)
                    }
                }
            }
        }
    }
}
