pragma Singleton
import QtQuick

// One place for colours, sizes and fonts, so Phosphor looks the same on
// macOS, Windows and Linux. Follows the light/dark setting.
//
// The neutrals carry a faint green-graphite tint, like the glass of an old
// phosphor screen; the accent is the glow.
QtObject {
    readonly property bool dark: Application.styleHints.colorScheme === Qt.ColorScheme.Dark
    readonly property bool amber: Prefs.accent === "amber"

    // Brand: phosphor green, or amber (Settings > Appearance). The light
    // amber is darkened until text in it passes WCAG AA (5.1:1 on white).
    readonly property color accent: amber ? (dark ? "#FFB000" : "#A35C00") : (dark ? "#2BD3A2" : "#0E9873")
    readonly property color accentHover: amber ? (dark ? "#FFC23D" : "#8A4E00") : (dark ? "#4FE3B7" : "#0B8264")
    readonly property color accentSoft: amber ? (dark ? "#3A2A0A" : "#FBEBD2") : (dark ? "#123A30" : "#DDF3EA")
    readonly property color accentGlow: Qt.alpha(accent, dark ? 0.28 : 0.18)
    readonly property color onAccent: amber ? (dark ? "#261800" : "#FFFFFF") : (dark ? "#04231A" : "#FFFFFF")
    // The glow on surfaces that are always dark (session toolbar, files panel)
    readonly property color glow: amber ? "#FFB000" : "#2BD3A2"

    readonly property color window: dark ? "#121618" : "#F4F7F6"
    readonly property color sidebar: dark ? "#0D1012" : "#E8EEEC"
    readonly property color sidebarSelected: dark ? "#1E2629" : "#D5E1DD"
    readonly property color surface: dark ? "#171C1E" : "#EEF2F1"
    readonly property color surfaceRaised: dark ? "#1B2124" : "#FFFFFF"
    readonly property color card: dark ? "#192023" : "#FFFFFF"
    readonly property color screen: dark ? "#0A0D0E" : "#1A2124"   // remote-screen placeholder glass
    readonly property color rowAlt: dark ? "#161B1D" : "#F0F4F3"
    readonly property color rowHover: dark ? "#20282B" : "#E6EDEB"
    readonly property color border: dark ? "#263033" : "#DAE2DF"
    readonly property color borderStrong: dark ? "#364346" : "#C4D0CC"

    readonly property color text: dark ? "#E6ECEA" : "#162020"
    readonly property color textSecondary: dark ? "#93A19D" : "#5C6B67"
    readonly property color textTertiary: dark ? "#66736F" : "#8C9A96"

    readonly property color success: dark ? "#3FCF73" : "#24985A"
    readonly property color successSoft: dark ? "#16351F" : "#E2F3E8"
    // In amber, warnings lean further to orange so they stay apart from the accent.
    readonly property color warning: amber ? (dark ? "#FF7F50" : "#C2410C") : (dark ? "#F0A14A" : "#C9761F")
    readonly property color warningSoft: dark ? "#3A2A16" : "#FAEEDD"
    readonly property color danger: dark ? "#FF6B61" : "#D13B30"
    readonly property color dangerSoft: dark ? "#3A1C1A" : "#FBE6E4"

    // Per-protocol tint, used for small labels and placeholder glyphs
    // onGlass: drawn on the always-dark screen placeholder, so use the bright tints.
    function protoColor(p, onGlass) {
        const d = dark || onGlass === true
        if (p === "rdp") return d ? "#6FB6FF" : "#2C74C9"
        if (p === "spice") return d ? "#C29BFF" : "#7547C6"
        if (p === "serial") return d ? "#FF9F7A" : "#C2512A"
        if (p === "ssh") return amber ? (d ? "#2BD3A2" : "#0E9873") : (d ? "#E6C35C" : "#A87C12")
        return onGlass === true ? glow : accent
    }
    function protoIcon(p) { return p === "rdp" ? "monitor" : p === "ssh" ? "terminal" : p === "spice" ? "servers" : p === "serial" ? "serial" : "vnc" }
    // Connections shown in a terminal rather than as a picture.
    function isTextProto(p) { return p === "ssh" || p === "serial" }

    readonly property string fontFamily: Qt.application.font.family
    readonly property string monoFamily: Qt.platform.os === "osx" ? "Menlo" : (Qt.platform.os === "windows" ? "Consolas" : "DejaVu Sans Mono")

    readonly property int fontSmall: 11
    readonly property int fontBody: 13
    readonly property int fontLarge: 15
    readonly property int fontTitle: 18
    readonly property int fontDisplay: 24

    readonly property int radius: 8
    readonly property int radiusLarge: 12
    readonly property int sidebarWidth: 236
    readonly property int rowHeight: 40
}
