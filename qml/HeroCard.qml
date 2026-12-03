import QtQuick

// Big icon tile + title + summary line, with buttons on the right.
Item {
    id: hero
    property string iconName
    property string title
    property string subtitle
    default property alias actions: actionRow.data
    height: 64

    Rectangle {
        id: tile
        width: 46; height: 46
        radius: 9
        color: PTheme.accent
        anchors.verticalCenter: parent.verticalCenter
        PIcon {
            anchors.centerIn: parent
            name: hero.iconName
            size: 24
            color: PTheme.onAccent
        }
    }
    Column {
        anchors.left: tile.right
        anchors.leftMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        spacing: 3
        Text {
            text: hero.title
            font.pixelSize: PTheme.fontTitle
            font.weight: Font.Bold
            color: PTheme.text
        }
        Text {
            text: hero.subtitle
            font.pixelSize: PTheme.fontBody
            color: PTheme.textSecondary
        }
    }
    Row {
        id: actionRow
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8
    }
}
