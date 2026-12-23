import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.12
import MasiChat 1.0
import "../components"

Item {
    id: root

    property int horizontalPadding: Theme.spacingMd
    signal backClicked()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Settings Header Bar (reuses GlassButton like Chat)
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 60

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spacingMd
                anchors.rightMargin: Theme.spacingMd

                GlassButton {
                    iconSource: "chevron-left.svg"
                    iconSize: 18
                    buttonSize: 38
                    onClicked: root.backClicked()
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: "Settings"
                    color: Theme.headerTitle
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                    font.weight: Font.Medium
                    font.letterSpacing: 0.4
                }

                Item { Layout.fillWidth: true }

                // Symmetric spacer
                Item { width: 38; height: 38 }
            }
        }

        // Scrollable Settings Body
        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            flickDeceleration: 3500
            maximumFlickVelocity: 1100
            contentWidth: width
            contentHeight: contentCol.implicitHeight + 36

            ScrollBar.vertical: ScrollBar {
                id: sScroll
                width: 6
                anchors.right: parent.right
                anchors.rightMargin: 4
                policy: ScrollBar.AsNeeded
                opacity: (flick.moving || sScroll.pressed || sScroll.hovered) ? 0.9 : 0.0
                Behavior on opacity { NumberAnimation { duration: 200 } }
                background: Item {}
                contentItem: Rectangle {
                    implicitWidth: 5
                    radius: 2.5
                    color: Qt.rgba(1, 1, 1, 0.22)
                }
            }

            ColumnLayout {
                id: contentCol
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(parent.width - root.horizontalPadding * 2, 620)
                spacing: 18

                // Brand / Logo Card
                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    implicitHeight: brandRow.implicitHeight + 28
                    radius: Theme.radiusBubble
                    color: Theme.agentBubbleBg
                    border.width: 1
                    border.color: Theme.agentBubbleBorder

                    RowLayout {
                        id: brandRow
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 14

                        AppIcon {
                            source: "masi-orb.svg"
                            iconSize: 48
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            Text {
                                text: "Masi Assistant"
                                color: Theme.textPrimary
                                font.family: Theme.fontFamily
                                font.pixelSize: 16
                                font.weight: Font.DemiBold
                            }

                            Text {
                                text: "Cross-platform Minimal AI UI • v0.1.0"
                                color: Theme.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                            }
                        }
                    }
                }

                // Section: Appearance
                Text {
                    text: "APPEARANCE"
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: 1.0
                    Layout.leftMargin: 6
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: appearanceCol.implicitHeight
                    radius: Theme.radiusBubble
                    color: Theme.agentBubbleBg
                    border.width: 1
                    border.color: Theme.agentBubbleBorder

                    ColumnLayout {
                        id: appearanceCol
                        anchors.fill: parent
                        spacing: 0

                        SettingsRow {
                            Layout.fillWidth: true
                            title: "Compact Messages"
                            subtitle: "Reduce padding between chat bubbles"
                            GlassSwitch {
                                checked: Theme.compactMode
                                onToggled: Theme.compactMode = value
                            }
                        }

                        SettingsRow {
                            Layout.fillWidth: true
                            title: "Smooth Animations"
                            subtitle: "Enable bubble entrance and panel transitions"
                            showDivider: false
                            GlassSwitch {
                                checked: Theme.animationsEnabled
                                onToggled: Theme.animationsEnabled = value
                            }
                        }
                    }
                }

                // Section: Chat & Input
                Text {
                    text: "CHAT & INPUT"
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: 1.0
                    Layout.leftMargin: 6
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: chatCol.implicitHeight
                    radius: Theme.radiusBubble
                    color: Theme.agentBubbleBg
                    border.width: 1
                    border.color: Theme.agentBubbleBorder

                    ColumnLayout {
                        id: chatCol
                        anchors.fill: parent
                        spacing: 0

                        SettingsRow {
                            Layout.fillWidth: true
                            title: "Markdown Formatting"
                            subtitle: "Render bold, italic, lists, and inline code"
                            GlassSwitch {
                                checked: Theme.markdownEnabled
                                onToggled: Theme.markdownEnabled = value
                            }
                        }

                        SettingsRow {
                            Layout.fillWidth: true
                            title: "Send with Enter"
                            subtitle: "Press Enter to send (Shift+Enter for new line)"
                            showDivider: false
                            GlassSwitch {
                                checked: Theme.sendWithEnter
                                onToggled: Theme.sendWithEnter = value
                            }
                        }
                    }
                }

                // Section: Agent & Gemini API
                Text {
                    text: "AGENT & GEMINI API"
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: 1.0
                    Layout.leftMargin: 6
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: agentCol.implicitHeight + 24
                    radius: Theme.radiusBubble
                    color: Theme.agentBubbleBg
                    border.width: 1
                    border.color: Theme.agentBubbleBorder

                    ColumnLayout {
                        id: agentCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        Text {
                            text: "API Key (Google AI Studio)"
                            color: Theme.textSecondary
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                        }

                        TextField {
                            id: apiKeyField
                            Layout.fillWidth: true
                            text: ChatController.apiKey
                            echoMode: TextInput.Password
                            placeholderText: "AIza..."
                            color: Theme.textPrimary
                            placeholderTextColor: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            selectByMouse: true
                            background: Rectangle {
                                radius: 10
                                color: Qt.rgba(1, 1, 1, 0.06)
                                border.width: 1
                                border.color: apiKeyField.activeFocus ? Theme.accent : Theme.agentBubbleBorder
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4

                                Text {
                                    text: "Model"
                                    color: Theme.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                }

                                TextField {
                                    id: modelField
                                    Layout.fillWidth: true
                                    text: ChatController.modelName
                                    placeholderText: "gemini-3.5-flash-lite"
                                    color: Theme.textPrimary
                                    placeholderTextColor: Theme.textMuted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    selectByMouse: true
                                    background: Rectangle {
                                        radius: 10
                                        color: Qt.rgba(1, 1, 1, 0.06)
                                        border.width: 1
                                        border.color: modelField.activeFocus ? Theme.accent : Theme.agentBubbleBorder
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.preferredWidth: 96
                                spacing: 4

                                Text {
                                    text: "Max Steps"
                                    color: Theme.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                }

                                TextField {
                                    id: maxStepsField
                                    Layout.fillWidth: true
                                    text: String(ChatController.maxToolSteps)
                                    validator: IntValidator { bottom: 1; top: 100 }
                                    color: Theme.textPrimary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    selectByMouse: true
                                    background: Rectangle {
                                        radius: 10
                                        color: Qt.rgba(1, 1, 1, 0.06)
                                        border.width: 1
                                        border.color: maxStepsField.activeFocus ? Theme.accent : Theme.agentBubbleBorder
                                    }
                                }
                            }
                        }

                        SettingsRow {
                            Layout.fillWidth: true
                            title: "Show Live Status Text"
                            subtitle: "Display short progress notes during tool execution"
                            showDivider: false
                            GlassSwitch {
                                id: statusTextSwitch
                                checked: ChatController.showStatusText
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Text {
                                id: saveNotice
                                Layout.fillWidth: true
                                text: "Saved to agent_config.json"
                                color: Theme.accent
                                font.family: Theme.fontFamily
                                font.pixelSize: 11
                                opacity: 0
                                Behavior on opacity { NumberAnimation { duration: 180 } }
                            }

                            Rectangle {
                                implicitWidth: 110
                                implicitHeight: 34
                                radius: 10
                                color: saveMouse.pressed ? Qt.rgba(0.31, 0.82, 0.77, 0.40)
                                                         : (saveMouse.containsMouse ? Qt.rgba(0.31, 0.82, 0.77, 0.28)
                                                                                    : Qt.rgba(0.31, 0.82, 0.77, 0.18))
                                border.width: 1
                                border.color: Qt.rgba(0.31, 0.82, 0.77, 0.55)

                                Text {
                                    anchors.centerIn: parent
                                    text: "Save API"
                                    color: Theme.textPrimary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }

                                MouseArea {
                                    id: saveMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        var steps = parseInt(maxStepsField.text)
                                        if (isNaN(steps) || steps < 1)
                                            steps = 20
                                        ChatController.saveAgentSettings(
                                            apiKeyField.text,
                                            modelField.text,
                                            steps,
                                            statusTextSwitch.checked)
                                        saveNotice.opacity = 1
                                        hideSaveTimer.restart()
                                    }
                                }

                                Timer {
                                    id: hideSaveTimer
                                    interval: 1800
                                    onTriggered: saveNotice.opacity = 0
                                }
                            }
                        }
                    }
                }

                // Section: Actions
                Text {
                    text: "ACTIONS"
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: 1.0
                    Layout.leftMargin: 6
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: actionsCol.implicitHeight
                    radius: Theme.radiusBubble
                    color: Theme.agentBubbleBg
                    border.width: 1
                    border.color: Theme.agentBubbleBorder

                    ColumnLayout {
                        id: actionsCol
                        anchors.fill: parent
                        spacing: 0

                        SettingsRow {
                            Layout.fillWidth: true
                            title: "Reset Current Chat"
                            subtitle: "Clear messages and start a fresh conversation"
                            showDivider: false

                            GlassButton {
                                iconSource: "new-chat.svg"
                                iconSize: 16
                                buttonSize: 34
                                circular: false
                                cornerRadius: 10
                                onClicked: {
                                    ChatController.startNewChat()
                                    root.backClicked()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
