pragma Singleton
import QtQuick

// One place for colours, sizes and fonts, so Phosphor looks the same on
// macOS, Windows and Linux. Follows the light/dark setting.
//
// The neutrals carry a faint green-graphite tint, like the glass of an old
// phosphor screen; the accent is the glow.
QtObject {
    readonly property bool dark: Application.styleHints.colorScheme === Qt.ColorScheme.Dark

    // Brand: phosphor green.
    // Light: a deeper green, so white text on it and green text on light
    // surfaces are easy to read (4.5:1 or better).
    readonly property color accent: (dark ? "#2BD3A2" : "#0B7F60")
    readonly property color accentHover: (dark ? "#4FE3B7" : "#096B51")
    // Accent used for text and small icons on tinted surfaces (accentSoft,
    // the selected sidebar row).
    readonly property color accentText: (dark ? "#2BD3A2" : "#0A7559")
    readonly property color accentSoft: (dark ? "#123A30" : "#DDF3EA")
    readonly property color accentGlow: Qt.alpha(accent, dark ? 0.28 : 0.18)
    readonly property color onAccent: (dark ? "#04231A" : "#FFFFFF")
    // The glow on surfaces that are always dark (session toolbar, files panel)
    readonly property color glow: "#2BD3A2"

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
    // Outlines of controls (check boxes, fields): at least 3:1 against the surface.
    readonly property color borderStrong: dark ? "#5E6E72" : "#82948E"

    readonly property color text: dark ? "#E6ECEA" : "#162020"
    readonly property color textSecondary: dark ? "#93A19D" : "#5C6B67"
    readonly property color textTertiary: dark ? "#7D8A86" : "#66746F"

    readonly property color success: dark ? "#3FCF73" : "#1F8A52"
    readonly property color successSoft: dark ? "#16351F" : "#E2F3E8"
    readonly property color warning: (dark ? "#F0A14A" : "#9E5A0C")
    readonly property color warningSoft: dark ? "#3A2A16" : "#FAEEDD"
    readonly property color danger: dark ? "#FF6B61" : "#C2352B"
    readonly property color dangerSoft: dark ? "#3A1C1A" : "#FBE6E4"

    // Surfaces that are always dark, whatever the appearance: the session
    // toolbar and screen, the files panel, the recording player, toasts.
    readonly property color chromeBg: "#08090A"
    readonly property color chromeBar: "#0B0E0F"
    readonly property color chromePanel: "#0E1213"
    readonly property color chromeSunken: "#0A0D0E"
    readonly property color chromeRaised: "#151B1D"
    readonly property color chromeHover: "#1C2427"
    readonly property color chromeLine: "#1F2729"
    readonly property color chromeDivider: "#2A3436"
    readonly property color chromeText: "#E6ECEA"
    readonly property color chromeTextSecondary: "#A7B4B0"
    readonly property color chromeTextTertiary: "#7F8D89"
    readonly property color chromeDanger: "#FF8A80"
    readonly property color chromeRecord: "#FF5A4E"
    readonly property color toast: dark ? "#2A3336" : "#1F2628"
    // A connection that's reachable (green) versus one that's open in
    // Phosphor right now (the accent, drawn with a ring so the two differ by
    // shape as well as colour).
    readonly property color online: dark ? "#3FCF73" : "#1F8A52"
    readonly property color offline: "#8A9692"
    readonly property color star: "#F5C84B"

    // Per-protocol tint, used for small labels and placeholder glyphs
    // onGlass: drawn on the always-dark screen placeholder, so use the bright tints.
    function protoColor(p, onGlass) {
        const d = dark || onGlass === true
        if (p === "rdp") return d ? "#6FB6FF" : "#2C74C9"
        if (p === "spice") return d ? "#C29BFF" : "#7547C6"
        if (p === "serial") return d ? "#FF9F7A" : "#C2512A"
        if (p === "ssh") return (d ? "#E6C35C" : "#8A6508")
        return onGlass === true ? glow : accent
    }
    function protoIcon(p) { return p === "rdp" ? "monitor" : p === "ssh" ? "terminal" : p === "spice" ? "servers" : p === "serial" ? "serial" : "vnc" }
    // Connections shown in a terminal rather than as a picture.
    function isTextProto(p) { return p === "ssh" || p === "serial" }

    // The same fonts on macOS, Windows and Linux: Phosphor brings its own
    // (src/main.cpp loads them and sets AppFont / AppMonoFont). Without
    // them, the system's fonts are used.
    readonly property string fontFamily: typeof AppFont !== "undefined" && AppFont !== "" ? AppFont : Qt.application.font.family
    readonly property string monoFamily: typeof AppMonoFont !== "undefined" && AppMonoFont !== "" ? AppMonoFont
                                       : Qt.platform.os === "osx" ? "Menlo" : (Qt.platform.os === "windows" ? "Consolas" : "DejaVu Sans Mono")
    // The platform's shortcut modifier, for showing shortcuts in menus and tips.
    readonly property bool mac: Qt.platform.os === "osx"
    function keys(mac, other) { return Qt.platform.os === "osx" ? mac : other }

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
