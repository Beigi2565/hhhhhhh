pragma Singleton
import QtQuick 2.12

QtObject {
    // --- Runtime UI Preferences (bound to SettingsPage) ---
    property bool animationsEnabled: true
    property bool markdownEnabled: true
    property bool compactMode: false
    property bool sendWithEnter: true

    // --- Brighter, Fresher Atmospheric Palette (Inspired by reference images) ---
    readonly property color bgBaseTop: "#13292C"
    readonly property color bgBaseMid: "#0E1D20"
    readonly property color bgBaseBottom: "#091214"

    // Two luminous radial color blobs for depth & vibrancy
    readonly property color bgGlowPrimary: "#24666B"    // Top-left luminous teal
    readonly property color bgGlowSecondary: "#1B5259"  // Bottom-right soft emerald-cyan

    readonly property color sidebarBg: "#0C181B"
    readonly property color sidebarItemHover: Qt.rgba(1, 1, 1, 0.065)
    readonly property color sidebarItemActive: Qt.rgba(0.31, 0.82, 0.77, 0.15)

    // --- Glassmorphic Surfaces ---
    readonly property color glassFill: Qt.rgba(1, 1, 1, 0.07)
    readonly property color glassFillHover: Qt.rgba(1, 1, 1, 0.125)
    readonly property color glassBorder: Qt.rgba(1, 1, 1, 0.12)

    // --- Message Bubbles (slightly brighter, airy glass) ---
    readonly property color userBubbleBg: Qt.rgba(0.14, 0.22, 0.24, 0.88)
    readonly property color userBubbleBorder: Qt.rgba(1, 1, 1, 0.11)

    readonly property color agentBubbleBg: Qt.rgba(0.10, 0.16, 0.18, 0.85)
    readonly property color agentBubbleBorder: Qt.rgba(1, 1, 1, 0.085)

    // --- Input Composer ---
    readonly property color inputBg: Qt.rgba(0.08, 0.13, 0.15, 0.92)
    readonly property color inputBorder: Qt.rgba(1, 1, 1, 0.11)
    readonly property color inputBorderFocus: Qt.rgba(0.35, 0.86, 0.80, 0.55)

    // --- Typography Colors ---
    readonly property color headerTitle: "#EEF5F5"
    readonly property color textPrimary: "#EDF4F4"
    readonly property color textSecondary: "#93A8AB"
    readonly property color textMuted: "#62797D"

    // --- Accent Colors ---
    readonly property color accent: "#4FD1C5"
    readonly property color accentHover: "#6EE7DC"
    readonly property color accentDim: "#216B6E"
    readonly property color accentOnButton: "#071416"

    // --- Radii & Spacing ---
    readonly property int radiusBubble: 18
    readonly property int radiusInput: 22
    readonly property int radiusButton: 12
    readonly property int spacingXs: 6
    readonly property int spacingSm: 10
    readonly property int spacingMd: 16
    readonly property int spacingLg: 24

    // --- Layout & Breakpoints ---
    readonly property int mobileBreakpoint: 600
    readonly property int tabletBreakpoint: 920
    readonly property int sidebarWidth: 260
    readonly property int maxChatWidth: 780

    // --- Animation Durations (ms) ---
    readonly property int animFast: animationsEnabled ? 150 : 0
    readonly property int animNormal: animationsEnabled ? 240 : 0
    readonly property int animSlow: animationsEnabled ? 360 : 0

    // --- Font Family ---
    readonly property string fontFamily: Qt.platform.os === "osx" ? "SF Pro Text"
                                       : Qt.platform.os === "windows" ? "Segoe UI"
                                       : "Inter"
}
