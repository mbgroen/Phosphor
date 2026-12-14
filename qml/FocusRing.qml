import QtQuick

// The keyboard focus ring: an accent outline just outside its parent, shown
// while "shown" is true (usually the parent's activeFocus or visualFocus).
// Drawn the same on every platform.
Rectangle {
    property bool shown: false
    property real gap: 2
    property real cornerRadius: PTheme.radius
    anchors.fill: parent
    anchors.margins: -gap - 2
    radius: cornerRadius + gap + 2
    color: "transparent"
    border.width: 2
    border.color: PTheme.accent
    visible: shown
    z: 100
}
