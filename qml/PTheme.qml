pragma Singleton
import QtQuick
import "Themes.js" as Themes

// One place for colours, sizes and fonts, so Phosphor looks the same on
// macOS, Windows and Linux. Follows the theme (Settings › Appearance, see
// Themes.js) and the light/dark setting: every theme has both.
//
// The default theme's neutrals carry a faint green-graphite tint, like the
// glass of an old phosphor screen; the accent is the glow.
QtObject {
    readonly property bool dark: Application.styleHints.colorScheme === Qt.ColorScheme.Dark
    readonly property string themeId: typeof Prefs !== "undefined" && Prefs && Themes.has(Prefs.theme) ? Prefs.theme : "phosphor"
    readonly property var t: Themes.resolve(themeId, dark)

    // Brand accent. Light themes use a deeper shade, so white text on it and
    // accent text on light surfaces are easy to read (4.5:1 or better).
    readonly property color accent: t.accent
    readonly property color accentHover: t.accentHover
    // Accent used for text and small icons on tinted surfaces (accentSoft,
    // the selected sidebar row).
    readonly property color accentText: t.accentText
    readonly property color accentSoft: t.accentSoft
    readonly property color accentGlow: Qt.alpha(accent, dark ? 0.28 : 0.18)
    readonly property color onAccent: t.onAccent
    // The glow on surfaces that are always dark (session toolbar, files panel)
    readonly property color glow: t.glow

    readonly property color window: t.window
    readonly property color sidebar: t.sidebar
    readonly property color sidebarSelected: t.sidebarSelected
    readonly property color surface: t.surface
    readonly property color surfaceRaised: t.surfaceRaised
    readonly property color card: t.card
    readonly property color screen: t.screen   // remote-screen placeholder glass
    readonly property color rowAlt: t.rowAlt
    readonly property color rowHover: t.rowHover
    readonly property color border: t.border
    // Outlines of controls (check boxes, fields): at least 3:1 against the surface.
    readonly property color borderStrong: t.borderStrong

    readonly property color text: t.text
    readonly property color textSecondary: t.textSecondary
    readonly property color textTertiary: t.textTertiary

    readonly property color success: t.success
    readonly property color successSoft: t.successSoft
    readonly property color warning: t.warning
    readonly property color warningSoft: t.warningSoft
    readonly property color danger: t.danger
    readonly property color dangerSoft: t.dangerSoft

    // Surfaces that are always dark, whatever the appearance: the session
    // toolbar and screen, the files panel, the recording player, toasts.
    readonly property color chromeBg: t.chromeBg
    readonly property color chromeBar: t.chromeBar
    readonly property color chromePanel: t.chromePanel
    readonly property color chromeSunken: t.chromeSunken
    readonly property color chromeRaised: t.chromeRaised
    readonly property color chromeHover: t.chromeHover
    readonly property color chromeLine: t.chromeLine
    readonly property color chromeDivider: t.chromeDivider
    readonly property color chromeText: t.chromeText
    readonly property color chromeTextSecondary: t.chromeTextSecondary
    readonly property color chromeTextTertiary: t.chromeTextTertiary
    readonly property color chromeDanger: t.chromeDanger
    readonly property color chromeRecord: t.chromeRecord
    readonly property color toast: t.toast
    // A connection that's reachable (green) versus one that's open in
    // Phosphor right now (the accent, drawn with a ring so the two differ by
    // shape as well as colour).
    readonly property color online: t.online
    readonly property color offline: t.offline
    readonly property color star: t.star

    // Theme shapes: how the selected sidebar row is marked ("bar" or
    // "fill") and whether screen previews get CRT scan lines.
    readonly property string selectionStyle: t.shape.selection
    readonly property bool scanlines: t.shape.scanlines
    // The logo at the top of the sidebar, in the theme's colour.
    readonly property url logo: Qt.resolvedUrl("icons/" + t.shape.logo + ".svg")

    // Per-protocol tint, used for small labels and placeholder glyphs
    // onGlass: drawn on the always-dark screen placeholder, so use the bright tints.
    function protoColor(p, onGlass) {
        const set = dark || onGlass === true ? t.glass : t.proto
        return set[p] || (onGlass === true ? glow : accent)
    }
    function protoIcon(p) { return p === "rdp" ? "monitor" : p === "ssh" ? "terminal" : p === "spice" ? "servers" : p === "serial" ? "serial" : "vnc" }
    // Connections shown in a terminal rather than as a picture.
    function isTextProto(p) { return p === "ssh" || p === "serial" }

    // Fonts: the theme lists families to try and the first one installed
    // wins. "$app" is the font Phosphor brings, the same on macOS, Windows
    // and Linux (src/main.cpp loads them and sets AppFont / AppMonoFont);
    // without them, the operating system's own (SystemFont).
    readonly property string appFont: typeof AppFont !== "undefined" && AppFont !== "" ? AppFont
                                    : (typeof SystemFont !== "undefined" ? SystemFont : "")
    readonly property string appMono: typeof AppMonoFont !== "undefined" && AppMonoFont !== "" ? AppMonoFont
                                    : Qt.platform.os === "osx" ? "Menlo" : (Qt.platform.os === "windows" ? "Consolas" : "DejaVu Sans Mono")
    readonly property var installedFonts: Qt.fontFamilies()
    function pickFont(list, fallback) {
        for (let i = 0; i < list.length; ++i) {
            const f = list[i]
            if (f === "$app") return fallback
            if (installedFonts.indexOf(f) >= 0) return f
        }
        return fallback
    }
    readonly property string fontFamily: pickFont(t.shape.fonts, appFont)
    readonly property string monoFamily: pickFont(t.shape.mono, appMono)
    // Text that sets no font of its own uses the application's font: keep
    // it the theme's.
    onFontFamilyChanged: if (typeof Prefs !== "undefined" && Prefs) Prefs.useFont(fontFamily)
    Component.onCompleted: if (typeof Prefs !== "undefined" && Prefs) Prefs.useFont(fontFamily)
    // The platform's shortcut modifier, for showing shortcuts in menus and tips.
    readonly property bool mac: Qt.platform.os === "osx"
    function keys(mac, other) { return Qt.platform.os === "osx" ? mac : other }

    readonly property int fontSmall: 11
    readonly property int fontBody: 13
    readonly property int fontLarge: 15
    readonly property int fontTitle: 18
    readonly property int fontDisplay: 24

    readonly property int radius: t.shape.radius
    readonly property int radiusLarge: t.shape.radiusLarge
    readonly property int sidebarWidth: 236
    readonly property int rowHeight: 40
}
