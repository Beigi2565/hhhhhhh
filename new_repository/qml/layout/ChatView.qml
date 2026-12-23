import QtQuick 2.12
import QtQuick.Controls 2.5
import MasiChat 1.0
import "../components"

Item {
    id: root

    property int horizontalPadding: Theme.spacingMd

    function scrollToBottom() {
        Qt.callLater(function() {
            if (messageList.count > 0)
                messageList.positionViewAtEnd()
        })
    }

    Connections {
        target: ChatController.messageModel
        onCountChanged: root.scrollToBottom()
    }

    Connections {
        target: ChatController
        onIsGeneratingChanged: {
            if (ChatController.isGenerating)
                root.scrollToBottom()
        }
        onStatusTextChanged: {
            if (ChatController.isGenerating && ChatController.showStatusText)
                root.scrollToBottom()
        }
    }

    ListView {
        id: messageList
        anchors.fill: parent
        clip: true
        spacing: Theme.compactMode ? 6 : 12
        topMargin: 12
        bottomMargin: 16
        boundsBehavior: Flickable.StopAtBounds
        flickDeceleration: 3500
        maximumFlickVelocity: 1100
        model: ChatController.messageModel

        ScrollBar.vertical: ScrollBar {
            id: vScroll
            width: 6
            padding: 0
            anchors.right: parent.right
            anchors.rightMargin: 4
            policy: ScrollBar.AsNeeded

            opacity: (messageList.moving || vScroll.pressed || vScroll.hovered) ? 0.9 : 0.0
            Behavior on opacity {
                NumberAnimation { duration: 200 }
            }

            background: Item {}
            contentItem: Rectangle {
                implicitWidth: 5
                radius: 2.5
                color: vScroll.pressed
                       ? Qt.rgba(0.31, 0.82, 0.77, 0.55)
                       : Qt.rgba(1, 1, 1, 0.22)
            }
        }

        delegate: Item {
            width: messageList.width
            height: bubbleItem.implicitHeight

            MessageBubble {
                id: bubbleItem
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(parent.width - root.horizontalPadding * 2, Theme.maxChatWidth)
                sender: model.sender
                text: model.text
                timestamp: model.timestamp
                isStreaming: model.isStreaming
                imagePaths: model.imagePaths
            }
        }

        footer: Item {
            id: footerRoot
            readonly property bool hasStatus: ChatController.showStatusText && ChatController.statusText.length > 0
            width: messageList.width
            height: ChatController.isGenerating ? (statusCol.implicitHeight + 18) : 0
            visible: ChatController.isGenerating

            Column {
                id: statusCol
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 6
                width: Math.min(parent.width - root.horizontalPadding * 2, Theme.maxChatWidth)
                spacing: 6

                TypingIndicator {
                    anchors.left: parent.left
                    running: ChatController.isGenerating
                }

                Item {
                    id: statusTextWrapper
                    width: parent.width
                    height: footerRoot.hasStatus ? statusLabel.implicitHeight : 0
                    visible: footerRoot.hasStatus
                    clip: true

                    Behavior on height {
                        NumberAnimation {
                            duration: Theme.animFast
                            easing.type: Easing.OutCubic
                        }
                    }

                    Text {
                        id: statusLabel
                        anchors.left: parent.left
                        anchors.leftMargin: 38 // align cleanly under the animated dots (28px orb + 10px spacing)
                        anchors.right: parent.right
                        text: ChatController.statusText
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        wrapMode: Text.NoWrap

                        opacity: 1.0
                        transform: Translate {
                            id: statusSlide
                            y: 0
                        }

                        onTextChanged: {
                            if (Theme.animationsEnabled && text.length > 0) {
                                statusEnterAnim.restart()
                            } else {
                                statusLabel.opacity = 1.0
                                statusSlide.y = 0
                            }
                        }

                        ParallelAnimation {
                            id: statusEnterAnim
                            NumberAnimation {
                                target: statusLabel
                                property: "opacity"
                                from: 0.0
                                to: 0.95
                                duration: Theme.animNormal
                                easing.type: Easing.OutCubic
                            }
                            NumberAnimation {
                                target: statusSlide
                                property: "y"
                                from: 6
                                to: 0
                                duration: Theme.animNormal
                                easing.type: Easing.OutCubic
                            }
                        }
                    }
                }
            }
        }
    }
}
