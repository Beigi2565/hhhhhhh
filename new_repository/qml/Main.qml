import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.12
import QtQuick.Window 2.12
import MasiChat 1.0
import "components"
import "layout"
import "pages"

ApplicationWindow {
    id: window
    visible: true
    width: 1120
    height: 760
    minimumWidth: 340
    minimumHeight: 520
    title: "Masi"

    readonly property bool isDesktopOS: Qt.platform.os !== "android" && Qt.platform.os !== "ios"
    flags: isDesktopOS ? (Qt.Window | Qt.FramelessWindowHint) : Qt.Window

    // Responsive Breakpoints
    readonly property bool isMobile: width < Theme.mobileBreakpoint
    readonly property bool isTablet: width >= Theme.mobileBreakpoint && width < Theme.tabletBreakpoint
    readonly property bool isDesktop: width >= Theme.tabletBreakpoint

    property bool desktopSidebarOpen: true

    onIsDesktopChanged: {
        if (isDesktop && mobileDrawer.opened)
            mobileDrawer.close()
    }

    // Brighter, Fresher Atmospheric Background with Two Luminous Teal Glow Blobs
    background: Item {
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.bgBaseTop }
                GradientStop { position: 0.45; color: Theme.bgBaseMid }
                GradientStop { position: 1.0; color: Theme.bgBaseBottom }
            }
        }

        Canvas {
            id: glowCanvas
            anchors.fill: parent
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)

                // Blob 1: Top-left luminous teal glow
                var r1 = Math.max(width, height) * 0.55
                var g1 = ctx.createRadialGradient(width * 0.16, height * 0.08, 0,
                                                  width * 0.16, height * 0.08, r1)
                g1.addColorStop(0.0, "rgba(36, 108, 114, 0.52)")
                g1.addColorStop(0.5, "rgba(24, 72, 77, 0.18)")
                g1.addColorStop(1.0, "rgba(14, 29, 32, 0.0)")
                ctx.fillStyle = g1
                ctx.fillRect(0, 0, width, height)

                // Blob 2: Bottom-right soft emerald-cyan glow
                var r2 = Math.max(width, height) * 0.50
                var g2 = ctx.createRadialGradient(width * 0.86, height * 0.84, 0,
                                                  width * 0.86, height * 0.84, r2)
                g2.addColorStop(0.0, "rgba(27, 88, 94, 0.42)")
                g2.addColorStop(0.5, "rgba(18, 56, 61, 0.14)")
                g2.addColorStop(1.0, "rgba(9, 18, 20, 0.0)")
                ctx.fillStyle = g2
                ctx.fillRect(0, 0, width, height)
            }
        }

        // Subtle outer border for frameless desktop window
        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.width: window.isDesktopOS && window.visibility !== Window.Maximized ? 1 : 0
            border.color: Qt.rgba(1, 1, 1, 0.10)
        }
    }

    // Slide-over Drawer for Mobile & Tablet
    Drawer {
        id: mobileDrawer
        width: Math.min(window.width * 0.78, Theme.sidebarWidth)
        height: window.height
        edge: Qt.LeftEdge
        interactive: !window.isDesktop && pageStack.depth === 1
        modal: true

        background: Rectangle {
            color: Theme.sidebarBg
        }

        Sidebar {
            anchors.fill: parent
            showCollapseButton: false
            onConversationSelected: mobileDrawer.close()
            onNewChatClicked: {
                ChatController.startNewChat()
                mobileDrawer.close()
            }
        }
    }

    // Page Stack: Chat Workspace <-> SettingsPage
    StackView {
        id: pageStack
        anchors.fill: parent
        initialItem: chatWorkspace

        pushEnter: Transition {
            PropertyAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.animNormal }
            PropertyAnimation { property: "x"; from: 28; to: 0; duration: Theme.animNormal; easing.type: Easing.OutCubic }
        }
        pushExit: Transition {
            PropertyAnimation { property: "opacity"; from: 1; to: 0.3; duration: Theme.animNormal }
        }
        popEnter: Transition {
            PropertyAnimation { property: "opacity"; from: 0.3; to: 1; duration: Theme.animNormal }
        }
        popExit: Transition {
            PropertyAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.animNormal }
            PropertyAnimation { property: "x"; from: 0; to: 28; duration: Theme.animNormal; easing.type: Easing.OutCubic }
        }
    }

    Component {
        id: settingsPageComponent
        SettingsPage {
            horizontalPadding: window.isMobile ? 14 : 24
            onBackClicked: pageStack.pop()
        }
    }

    Item {
        id: chatWorkspace

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // Persistent Collapsible Sidebar for Desktop
            Item {
                id: desktopSidebarContainer
                Layout.fillHeight: true
                Layout.preferredWidth: (window.isDesktop && window.desktopSidebarOpen) ? Theme.sidebarWidth : 0
                visible: Layout.preferredWidth > 0
                clip: true

                Behavior on Layout.preferredWidth {
                    NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic }
                }

                Sidebar {
                    width: Theme.sidebarWidth
                    height: parent.height
                    showCollapseButton: true
                    onCollapseClicked: window.desktopSidebarOpen = false
                    onNewChatClicked: ChatController.startNewChat()
                }
            }

            // Main Chat Area
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                HeaderBar {
                    Layout.fillWidth: true
                    targetWindow: window
                    isDesktop: window.isDesktop
                    sidebarOpen: window.desktopSidebarOpen
                    showMenuButton: !window.isDesktop || !window.desktopSidebarOpen
                    onMenuClicked: {
                        if (window.isDesktop)
                            window.desktopSidebarOpen = true
                        else
                            mobileDrawer.open()
                    }
                    onNewChatClicked: ChatController.startNewChat()
                    onSettingsClicked: pageStack.push(settingsPageComponent)
                }

                ChatView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    horizontalPadding: window.isMobile ? 14 : 24
                }

                // Bottom Floating Input Composer
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: inputBox.implicitHeight + (window.isMobile ? 16 : 24)

                    ChatInputBox {
                        id: inputBox
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: window.isMobile ? 12 : 18
                        width: Math.min(parent.width - (window.isMobile ? 28 : 48), Theme.maxChatWidth)
                        isGenerating: ChatController.isGenerating

                        onSendMessage: ChatController.sendMessage(text)
                        onAttachClicked: {
                            console.log("Attach clicked - ready for file/image picker module")
                        }
                    }
                }
            }
        }
    }

    WindowResizeHandles {
        targetWindow: window
    }
}
