import QtQuick
import QtQuick.Controls.Basic

// Button with four looks: "primary" (accent fill), "secondary" (outlined),
// "danger" (red fill, for something that can't be undone) and "link".
// Shows the focus ring when reached with the keyboard.
Button {
    id: control
    property string kind: "secondary"
    property string iconName: ""
    property color tint: kind === "primary" ? PTheme.onAccent : kind === "danger" ? (PTheme.dark ? "#2A0705" : "#FFFFFF")
                       : (kind === "link" ? PTheme.accent : PTheme.text)

    implicitHeight: kind === "link" ? 22 : 30
    leftPadding: kind === "link" ? 2 : 12
    rightPadding: kind === "link" ? 2 : 12
    font.pixelSize: PTheme.fontBody
    font.weight: kind === "primary" || kind === "danger" ? Font.DemiBold : Font.Normal
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    // Return presses a button that has the keyboard focus, as Space does.
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    contentItem: Row {
        spacing: 7
        PIcon {
            visible: control.iconName !== ""
            name: control.iconName
            size: 15
            color: control.tint
            opacity: control.enabled ? 1 : 0.5
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            text: control.text
            font: control.font
            color: control.tint
            opacity: control.enabled ? 1 : 0.5
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    background: Rectangle {
        radius: PTheme.radius
        color: {
            if (control.kind === "link") return "transparent"
            if (control.kind === "danger")
                return !control.enabled ? Qt.alpha(PTheme.danger, 0.45) : (control.down ? Qt.darker(PTheme.danger, 1.15) : PTheme.danger)
            if (control.kind === "primary")
                return !control.enabled ? Qt.alpha(PTheme.accent, 0.45)
                     : (control.down ? Qt.darker(PTheme.accent, 1.15) : (control.hovered ? PTheme.accentHover : PTheme.accent))
            return control.down ? PTheme.rowHover : (control.hovered ? PTheme.rowAlt : PTheme.surfaceRaised)
        }
        border.width: control.kind === "secondary" ? 1 : 0
        border.color: PTheme.border
        FocusRing { shown: control.visualFocus; cornerRadius: PTheme.radius; gap: 1 }
    }
}
