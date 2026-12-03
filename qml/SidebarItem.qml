import QtQuick

Rectangle {
    id: item
    property string iconName
    property string label
    property int count: -1
    property bool selected: false
    property color dotColor: "transparent"
    signal clicked()

    width: parent ? parent.width : 200
    height: 30
    radius: 6
    color: selected ? PTheme.sidebarSelected : (mouse.containsMouse ? Qt.alpha(PTheme.sidebarSelected, 0.5) : "transparent")

    Row {
        anchors.left: parent.left
        anchors.leftMargin: 9
        anchors.verticalCenter: parent.verticalCenter
        spacing: 9
        Item {
            width: 17; height: 17
            anchors.verticalCenter: parent.verticalCenter
            PIcon {
                anchors.centerIn: parent
                visible: item.iconName !== ""
                name: item.iconName
                size: 17
                color: item.selected ? PTheme.accent : PTheme.textSecondary
            }
            Rectangle {
                anchors.centerIn: parent
                visible: item.iconName === ""
                width: 9; height: 9; radius: 4.5
                color: item.dotColor
            }
        }
        Text {
            text: item.label
            font.pixelSize: PTheme.fontBody + 1
            color: PTheme.text
            elide: Text.ElideRight
            width: item.width - 80
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    Rectangle {
        visible: item.count >= 0
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(22, countText.implicitWidth + 10)
        height: 18
        radius: 9
        color: PTheme.dark ? "#3A3B40" : "#E2E2E6"
        Text {
            id: countText
            anchors.centerIn: parent
            text: item.count
            font.pixelSize: PTheme.fontSmall
            font.weight: Font.Medium
            color: PTheme.textSecondary
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: item.clicked()
    }
}
