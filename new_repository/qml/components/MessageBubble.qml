import QtQuick 2.12
import QtQuick.Layouts 1.12
import MasiChat 1.0

Item {
    id: root

    property string sender: ""
    property string text: ""
    property string timestamp: ""
    property bool isStreaming: false
    property var imagePaths: []

    readonly property bool isUser: sender === "user"
    readonly property real maxBubbleWidth: Math.min(width * 0.78, 560)
    readonly property bool hasImages: imagePaths !== undefined && imagePaths !== null && imagePaths.length > 0

    function toFileUrl(path) {
        if (!path)
            return ""
        var s = String(path).trim()
        if (s.indexOf("file://") === 0 || s.indexOf("qrc:") === 0 || s.indexOf("http") === 0)
            return s
        s = s.replace(/\\/g, "/")
        if (s.length > 1 && s.charAt(1) === ":")
            return "file:///" + s
        return "file://" + s
    }

    implicitHeight: rowLayout.implicitHeight + Theme.spacingSm

    // Smooth entrance animation
    opacity: 0
    transform: Translate {
        id: slideTransform
        y: 10
    }

    Component.onCompleted: enterAnim.start()

    ParallelAnimation {
        id: enterAnim
        NumberAnimation {
            target: root
            property: "opacity"
            from: 0; to: 1
            duration: Theme.animNormal
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: slideTransform
            property: "y"
            from: 10; to: 0
            duration: Theme.animNormal
            easing.type: Easing.OutCubic
        }
    }

    RowLayout {
        id: rowLayout
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        spacing: Theme.spacingSm

        // Push user messages to the right
        Item {
            Layout.fillWidth: true
            visible: root.isUser
        }

        // Agent avatar on the left (bottom-aligned)
        AppIcon {
            visible: !root.isUser
            source: "masi-orb.svg"
            iconSize: 28
            Layout.alignment: Qt.AlignBottom
            Layout.bottomMargin: 2
        }

        // Message Bubble Card
        Rectangle {
            id: bubble
            radius: Theme.radiusBubble
            color: root.isUser ? Theme.userBubbleBg : Theme.agentBubbleBg
            border.width: 1
            border.color: root.isUser ? Theme.userBubbleBorder : Theme.agentBubbleBorder

            readonly property int padH: Theme.compactMode ? 12 : 15
            readonly property int padV: Theme.compactMode ? 8 : 11
            readonly property real targetImageWidth: Math.max(180, Math.min(root.maxBubbleWidth - padH * 2, 460))

            implicitWidth: Math.min(
                Math.max(
                    root.text.length > 0 ? messageText.implicitWidth : 0,
                    root.hasImages ? targetImageWidth : 0
                ) + padH * 2,
                root.maxBubbleWidth
            )
            implicitHeight: bubbleContent.implicitHeight + padV * 2

            Layout.maximumWidth: root.maxBubbleWidth

            function formatSimpleMarkdown(raw) {
                if (!raw)
                    return ""
                var s = raw
                    .replace(/&/g, "&amp;")
                    .replace(/</g, "&lt;")
                    .replace(/>/g, "&gt;")
                if (!Theme.markdownEnabled)
                    return s.replace(/\n/g, "<br/>")
                s = s.replace(/`([^`]+)`/g, "<font face='monospace' color='#67E8F9'>$1</font>")
                s = s.replace(/\*\*([^*]+)\*\*/g, "<b>$1</b>")
                s = s.replace(/\*([^*]+)\*/g, "<i>$1</i>")
                s = s.replace(/\[([^\]]+)\]\(([^)]+)\)/g, "<a href='$2'>$1</a>")
                s = s.replace(/(^|\n)- /g, "$1• ")
                s = s.replace(/\n/g, "<br/>")
                return s
            }

            Column {
                id: bubbleContent
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: bubble.padV
                anchors.leftMargin: bubble.padH
                anchors.rightMargin: bubble.padH
                spacing: Theme.spacingSm

                Text {
                    id: messageText
                    visible: root.text.length > 0
                    width: parent.width
                    text: bubble.formatSimpleMarkdown(root.text)
                    textFormat: Text.RichText
                    wrapMode: Text.Wrap
                    color: Theme.textPrimary
                    linkColor: Theme.accent
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    lineHeight: 1.35

                    onLinkActivated: Qt.openUrlExternally(link)
                }

                // Attached images sent by the agent alongside text
                Repeater {
                    model: root.hasImages ? root.imagePaths : []

                    delegate: Rectangle {
                        id: imgCard
                        readonly property string fileUrl: root.toFileUrl(modelData)
                        width: Math.min(bubble.targetImageWidth, bubbleContent.width)
                        height: imgItem.status === Image.Ready && imgItem.implicitWidth > 0
                                ? Math.min(280, Math.max(96, width * (imgItem.implicitHeight / imgItem.implicitWidth)))
                                : 160
                        radius: 12
                        clip: true
                        color: Qt.rgba(0, 0, 0, 0.25)
                        border.width: 1
                        border.color: Theme.agentBubbleBorder

                        Image {
                            id: imgItem
                            anchors.fill: parent
                            source: imgCard.fileUrl
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            cache: true
                        }

                        Text {
                            anchors.centerIn: parent
                            visible: imgItem.status === Image.Error
                            text: "Image unavailable"
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: Qt.openUrlExternally(imgCard.fileUrl)
                        }
                    }
                }
            }
        }

        // Push agent messages to the left
        Item {
            Layout.fillWidth: true
            visible: !root.isUser
        }
    }
}
