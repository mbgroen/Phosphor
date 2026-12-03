import QtQuick

Rectangle {
    id: item
    property string iconName
    property string label
    property int count: -1
    property bool selected: false
    signal clicked()

    width: parent ? parent.width : 200
    height: 32
    radius: PTheme.radius
    color: selected ? PTheme.sidebarSelected : (mouse.containsMouse ? Qt.alpha(PTheme.sidebarSelected, 0.55) : "transparent")

    // Glow bar on the selected item
    Rectangle {
        visible: item.selected
        x: 0
        anchors.verticalCenter: parent.verticalCenter
        width: 3; height: 16; radius: 1.5
        color: PTheme.accent
    }

    Row {
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10
        PIcon {
            name: item.iconName
            size: 17
            color: item.selected ? PTheme.accent : PTheme.textSecondary
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            text: item.label
            font.pixelSize: PTheme.fontBody + 1
            font.weight: item.selected ? Font.DemiBold : Font.Normal
            color: PTheme.text
            elide: Text.ElideRight
            width: item.width - 80
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    Text {
        visible: item.count >= 0
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: item.count
        font.pixelSize: PTheme.fontSmall + 1
        font.family: PTheme.monoFamily
        color: item.selected ? PTheme.accent : PTheme.textTertiary
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: item.clicked()
    }
}
