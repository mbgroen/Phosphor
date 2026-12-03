pragma Singleton
import QtQuick

// One place for colours, sizes and fonts, so Phosphor looks the same on
// macOS, Windows and Linux. Follows the system light/dark setting.
QtObject {
    readonly property bool dark: Application.styleHints.colorScheme === Qt.ColorScheme.Dark

    // Brand: a phosphor-screen green
    readonly property color accent: dark ? "#2BD3A2" : "#0F9B78"
    readonly property color accentHover: dark ? "#45E0B2" : "#0C8568"
    readonly property color accentSoft: dark ? "#163A31" : "#E3F5EF"
    readonly property color onAccent: dark ? "#06231B" : "#FFFFFF"

    readonly property color window: dark ? "#1C1D1F" : "#FFFFFF"
    readonly property color sidebar: dark ? "#232427" : "#EDEDEF"
    readonly property color sidebarSelected: dark ? "#34363A" : "#DCDCDF"
    readonly property color surface: dark ? "#26272A" : "#F8F8F9"
    readonly property color surfaceRaised: dark ? "#2C2D31" : "#FFFFFF"
    readonly property color rowAlt: dark ? "#222326" : "#F5F5F6"
    readonly property color rowHover: dark ? "#2E3034" : "#EEEEF0"
    readonly property color border: dark ? "#3A3B3F" : "#E1E1E4"
    readonly property color borderStrong: dark ? "#4A4B50" : "#CFCFD4"

    readonly property color text: dark ? "#ECECEE" : "#1D1D1F"
    readonly property color textSecondary: dark ? "#A0A1A7" : "#6E6E73"
    readonly property color textTertiary: dark ? "#75767C" : "#9A9AA0"

    readonly property color success: dark ? "#3FCF73" : "#2E9E57"
    readonly property color successSoft: dark ? "#183A25" : "#E5F4EA"
    readonly property color warning: dark ? "#F0A14A" : "#D9822B"
    readonly property color warningSoft: dark ? "#3D2B17" : "#FBEEDF"
    readonly property color danger: dark ? "#FF6B61" : "#D93B30"

    readonly property string fontFamily: Qt.application.font.family
    readonly property string monoFamily: Qt.platform.os === "osx" ? "Menlo" : (Qt.platform.os === "windows" ? "Consolas" : "DejaVu Sans Mono")

    readonly property int fontSmall: 11
    readonly property int fontBody: 13
    readonly property int fontLarge: 15
    readonly property int fontTitle: 17

    readonly property int radius: 7
    readonly property int sidebarWidth: 232
    readonly property int rowHeight: 34
}
