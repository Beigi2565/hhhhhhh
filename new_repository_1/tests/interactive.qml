import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import QtQuick.Window 2.12

Window {
    id: root
    width: 640
    height: 620
    visible: true
    title: "MasiAuto Interactive Test Suite (Record / Replay / UIA / Tray)"
    color: "#1e1e2e"

    onClosing: {
        close.accepted = false
        root.hide()
    }

    Component.onCompleted: {
        masiAuto.logMessage.connect(function(msg) {
            logArea.append(msg)
        })
        logArea.clear()
        masiAuto.probeCapabilities()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        // Status Header
        RowLayout {
            Layout.fillWidth: true
            Rectangle {
                width: 12
                height: 12
                radius: 6
                color: masiAuto.active ? "#f38ba8" : "#a6e3a1"
            }
            Label {
                text: "Status: " + masiAuto.statusText + " | Events: " + masiAuto.recordedEventCount
                color: "#cdd6f4"
                font.pixelSize: 13
                Layout.fillWidth: true
            }
            Button {
                text: "Hide to Tray"
                onClicked: root.hide()
            }
            Button {
                text: "Quit App"
                onClicked: Qt.quit()
            }
        }

        // Section 1: OS Capabilities, Parallel Desktop & Screenshot
        GroupBox {
            Layout.fillWidth: true
            title: "1. OS Capability Probe, Parallel Desktop & Screenshot"
            RowLayout {
                anchors.fill: parent
                spacing: 8
                Button {
                    Layout.fillWidth: true
                    text: "Probe Capabilities"
                    onClicked: {
                        logArea.clear()
                        masiAuto.probeCapabilities()
                    }
                }
                Button {
                    Layout.fillWidth: true
                    text: "Test Parallel Desktop"
                    onClicked: masiAuto.testParallelDesktopHiddenRun()
                }
                Button {
                    Layout.fillWidth: true
                    text: "Screenshot Next to .exe"
                    onClicked: masiAuto.saveScreenshotNextToExe("", "PNG", 90, -1)
                }
            }
        }

        // Section 2: Recording Configuration
        GroupBox {
            Layout.fillWidth: true
            title: "2. Record User Actions (Mouse + Clicks + Keyboard + UIA)"
            ColumnLayout {
                anchors.fill: parent
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Mouse Rate (Hz):"; color: "#cdd6f4" }
                    SpinBox {
                        id: hzSpin
                        from: 0
                        to: 120
                        value: 20
                        stepSize: 5
                    }
                    CheckBox {
                        id: moveCheck
                        text: "Record Mouse Moves"
                        checked: true
                    }
                    CheckBox {
                        id: uiaCheck
                        text: "Capture UIA Targets"
                        checked: true
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        Layout.fillWidth: true
                        enabled: !masiAuto.recording
                        text: "Start Recording"
                        onClicked: masiAuto.startRecording(hzSpin.value, moveCheck.checked, uiaCheck.checked)
                    }
                    Button {
                        Layout.fillWidth: true
                        enabled: masiAuto.recording
                        text: "Stop & Save Session"
                        onClicked: masiAuto.stopRecordingAndSave("last_session.json")
                    }
                }
            }
        }

        // Section 3: Replay Modes
        GroupBox {
            Layout.fillWidth: true
            title: "3. Replay Recorded Session (Smart Engine)"
            ColumnLayout {
                anchors.fill: parent
                spacing: 6
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        Layout.fillWidth: true
                        text: "Auto-Switch Replay"
                        onClicked: masiAuto.replayAutoSwitch(allowVisibleFallbackCheck.checked, 1.0)
                    }
                    CheckBox {
                        id: allowVisibleFallbackCheck
                        text: "Allow Visible Fallback"
                        checked: true
                    }
                    Button {
                        text: "Stop"
                        onClicked: masiAuto.stopReplay()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        Layout.fillWidth: true
                        text: "Force Visible (Active Desktop)"
                        onClicked: masiAuto.replayVisible(1.0)
                    }
                    Button {
                        Layout.fillWidth: true
                        text: "Replay Visible (UIA)"
                        onClicked: masiAuto.replayVisibleUia()
                    }
                    Button {
                        Layout.fillWidth: true
                        text: "Force Background (UIA)"
                        onClicked: masiAuto.replayBackgroundUia()
                    }
                }
            }
        }

        // Section 4: Parallel Browser Automation (Chrome/Edge CDP 1920x1080)
        GroupBox {
            Layout.fillWidth: true
            title: "4. Browser Profiles, Visible Record & Hidden Headless Replay (1920x1080)"
            ColumnLayout {
                anchors.fill: parent
                spacing: 6
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Button {
                        text: "Scan Chrome Profiles"
                        onClicked: masiAuto.listSystemChromeProfiles()
                    }
                    Label { text: "Profile:"; color: "#cdd6f4" }
                    TextField {
                        id: profileField
                        Layout.preferredWidth: 100
                        text: "Default"
                        placeholderText: "Profile 1..."
                    }
                    Button {
                        text: "Sync to Bot"
                        onClicked: masiAuto.syncSystemProfileToBot(profileField.text)
                    }
                    Label { text: "Hz:"; color: "#cdd6f4" }
                    SpinBox {
                        id: browserHzSpin
                        from: 0
                        to: 60
                        value: 20
                        stepSize: 5
                    }
                    CheckBox {
                        id: headlessReplayCheck
                        text: "Headless"
                        checked: true
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Button {
                        Layout.fillWidth: true
                        enabled: !masiAuto.browserRecording
                        text: "1. Record Browser (Visible)"
                        onClicked: masiAuto.startBrowserRecording(profileField.text, browserHzSpin.value)
                    }
                    Button {
                        enabled: masiAuto.browserRecording
                        text: "+ Screenshot Step"
                        onClicked: masiAuto.addBrowserScreenshotStep()
                    }
                    Button {
                        enabled: masiAuto.browserRecording
                        text: "Stop Browser Rec"
                        onClicked: masiAuto.stopBrowserRecordingAndSave("last_browser_session.json")
                    }
                    Button {
                        Layout.fillWidth: true
                        enabled: !masiAuto.browserRecording
                        text: "2. Replay Browser"
                        onClicked: masiAuto.replayBrowserSession(headlessReplayCheck.checked, profileField.text, 1.0)
                    }
                    Button {
                        text: "Close"
                        onClicked: masiAuto.closeBrowser()
                    }
                }
            }
        }

        // Log Output
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            TextArea {
                id: logArea
                readOnly: true
                wrapMode: TextArea.Wrap
                color: "#a6e3a1"
                background: Rectangle { color: "#11111b"; radius: 6 }
                text: "Click 'Probe OS Capabilities' to verify desktop permissions."
            }
        }
    }
}
