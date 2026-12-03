import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: control
    property bool mono: false
    implicitHeight: 30
    leftPadding: 10
    rightPadding: 10
    font.pixelSize: PTheme.fontBody
    font.family: mono ? PTheme.monoFamily : PTheme.fontFamily
    color: PTheme.text
    placeholderTextColor: PTheme.textTertiary
    selectionColor: Qt.alpha(PTheme.accent, 0.35)
    selectedTextColor: PTheme.text
    background: Rectangle {
        radius: PTheme.radius
        color: PTheme.surfaceRaised
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? PTheme.accent : PTheme.border
    }
}
