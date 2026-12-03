import QtQuick

// Top bar of the content area: title, subtitle, optional right-hand items,
// and an accent line underneath.
Rectangle {
    id: header
    property string title
    property string subtitle
    default property alias trailing: trailingRow.data
    height: 56
    color: PTheme.window

    Column {
        anchors.left: parent.left
        anchors.leftMargin: 20
        anchors.verticalCenter: parent.verticalCenter
        spacing: 1
        Text {
            text: header.title
            font.pixelSize: PTheme.fontLarge
            font.weight: Font.Bold
            color: PTheme.text
        }
        Text {
            text: header.subtitle
            visible: text !== ""
            font.pixelSize: PTheme.fontSmall + 1
            color: PTheme.textSecondary
        }
    }

    Row {
        id: trailingRow
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        spacing: 6
    }

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 2
        color: PTheme.accent
    }
}
