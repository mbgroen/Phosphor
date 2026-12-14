import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: control
    property bool mono: false
    // Outline it in red (a required field left empty, say).
    property bool error: false
    Accessible.name: placeholderText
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
        border.width: control.activeFocus || control.error ? 2 : 1
        border.color: control.error ? PTheme.danger : control.activeFocus ? PTheme.accent : PTheme.borderStrong
    }
}
