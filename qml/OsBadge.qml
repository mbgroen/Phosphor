import QtQuick
import "Systems.js" as Systems

// Small outlined label for the remote operating system ("Linux", "Pi", …).
Rectangle {
    property string os: "unknown"
    readonly property string label: Systems.badge(os)
    visible: label !== ""
    implicitWidth: t.implicitWidth + 10
    implicitHeight: 17
    radius: 4
    color: "transparent"
    border.color: PTheme.borderStrong
    Text {
        font.family: PTheme.fontFamily
        id: t
        anchors.centerIn: parent
        text: parent.label
        font.pixelSize: 10
        color: PTheme.textSecondary
    }
}
