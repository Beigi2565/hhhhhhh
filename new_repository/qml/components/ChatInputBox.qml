import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.12
import MasiChat 1.0

Item {
    id: root

    property bool isGenerating: false
    readonly property bool hasText: inputArea.text.trim().length > 0

    signal sendMessage(string text)
    signal attachClicked()

    implicitHeight: container.implicitHeight

    function submit() {
        if (!hasText || isGenerating)
            return
        const msg = inputArea.text.trim()
        inputArea.clear()
        sendMessage(msg)
    }

    Rectangle {
        id: container
        anchors.left: parent.left
        anchors.right: parent.right
        radius: Theme.radiusInput
        color: Theme.inputBg
        border.width: 1
        border.color: inputArea.activeFocus ? Theme.inputBorderFocus : Theme.inputBorder

        implicitHeight: mainCol.implicitHeight + 24

        Behavior on border.color {
            ColorAnimation { duration: Theme.animFast }
        }

        ColumnLayout {
            id: mainCol
            anchors.fill: parent
            anchors.margins: 12
            spacing: 10

            // Top Row: Masi orb + Auto-expanding TextArea
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                AppIcon {
                    source: "masi-orb.svg"
                    iconSize: 22
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: 5
                }

                ScrollView {
                    id: textScroll
                    Layout.fillWidth: true
                    Layout.maximumHeight: 130
                    implicitHeight: Math.min(Math.max(inputArea.contentHeight + 8, 34), 130)
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    TextArea {
                        id: inputArea
                        width: textScroll.availableWidth
                        placeholderText: "Ask anything..."
                        placeholderTextColor: Theme.textSecondary
                        color: Theme.textPrimary
                        selectionColor: Theme.accentDim
                        selectedTextColor: Theme.textPrimary
                        wrapMode: TextArea.Wrap
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        background: null
                        padding: 4
                        leftPadding: 2
                        rightPadding: 4

                        Keys.onReturnPressed: {
                            if (!Theme.sendWithEnter || (event.modifiers & Qt.ShiftModifier)) {
                                event.accepted = false
                            } else {
                                event.accepted = true
                                root.submit()
                            }
                        }
                    }
                }
            }

            // Bottom Row: Action buttons (+ on left, Send on right)
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                GlassButton {
                    iconSource: "plus.svg"
                    iconSize: 16
                    buttonSize: 32
                    circular: false
                    cornerRadius: 10
                    onClicked: root.attachClicked()
                }

                Item { Layout.fillWidth: true }

                // Circular Send Button
                Rectangle {
                    id: sendBtn
                    width: 34
                    height: 34
                    radius: 17
                    color: root.hasText && !root.isGenerating
                           ? (sendMouse.containsMouse ? Theme.accentHover : Theme.accent)
                           : Theme.accent
                    opacity: root.hasText && !root.isGenerating ? 1.0 : 0.38
                    scale: sendMouse.pressed && root.hasText ? 0.90 : 1.0

                    Behavior on color { ColorAnimation { duration: Theme.animFast } }
                    Behavior on opacity { NumberAnimation { duration: Theme.animFast } }
                    Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }

                    AppIcon {
                        anchors.centerIn: parent
                        source: "send.svg"
                        iconSize: 16
                    }

                    MouseArea {
                        id: sendMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: root.hasText && !root.isGenerating ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: root.submit()
                    }
                }
            }
        }
    }
}
