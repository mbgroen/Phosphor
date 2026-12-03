import QtQuick
import QtQuick.Controls.Basic

// Button with three looks: "primary" (accent fill), "secondary" (outlined), "link".
Button {
    id: control
    property string kind: "secondary"
    property string iconName: ""
    property color tint: kind === "primary" ? PTheme.onAccent : (kind === "link" ? PTheme.accent : PTheme.text)

    implicitHeight: kind === "link" ? 22 : 30
    leftPadding: kind === "link" ? 2 : 12
    rightPadding: kind === "link" ? 2 : 12
    font.pixelSize: PTheme.fontBody
    font.weight: kind === "primary" ? Font.DemiBold : Font.Normal
    hoverEnabled: true
    focusPolicy: Qt.TabFocus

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
        visible: control.kind !== "link"
        radius: PTheme.radius
        color: {
            if (control.kind === "primary")
                return !control.enabled ? Qt.alpha(PTheme.accent, 0.45)
                     : (control.down ? Qt.darker(PTheme.accent, 1.15) : (control.hovered ? PTheme.accentHover : PTheme.accent))
            return control.down ? PTheme.rowHover : (control.hovered ? PTheme.rowAlt : PTheme.surfaceRaised)
        }
        border.width: control.kind === "primary" ? 0 : 1
        border.color: control.activeFocus ? PTheme.accent : PTheme.border
    }
}
