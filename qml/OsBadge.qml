import QtQuick

// Small outlined label for the remote operating system ("Linux", "Pi", …).
Rectangle {
    property string os: "unknown"
    readonly property string label: ({ windows: "Win", linux: "Linux", macOS: "Mac", raspberryPi: "Pi" })[os] || ""
    visible: label !== ""
    implicitWidth: t.implicitWidth + 10
    implicitHeight: 17
    radius: 4
    color: "transparent"
    border.color: PTheme.borderStrong
    Text {
        id: t
        anchors.centerIn: parent
        text: parent.label
        font.pixelSize: 10
        color: PTheme.textSecondary
    }
}
