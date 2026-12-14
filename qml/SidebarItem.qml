import QtQuick

Rectangle {
    id: sideItem
    property string iconName
    property string label
    property int count: -1
    property bool selected: false
    // Something is being dragged over it that it can take.
    property bool dropHighlight: false
    // Typing a new name in place (groups).
    property bool editing: false
    signal clicked()
    signal doubleClicked()
    signal rightClicked(real x, real y)
    signal renamed(string text)
    signal editCancelled()

    width: parent ? parent.width : 200
    height: 32
    activeFocusOnTab: !editing
    Accessible.role: Accessible.PageTab
    Accessible.name: label + (count >= 0 ? ", " + count : "")
    Accessible.selected: selected
    Accessible.onPressAction: sideItem.clicked()
    Keys.onReturnPressed: sideItem.clicked()
    Keys.onSpacePressed: sideItem.clicked()
    // F2 (Return on a Mac's Finder) renames a group, the same everywhere: F2.
    Keys.onPressed: (e) => { if (e.key === Qt.Key_F2) { sideItem.doubleClicked(); e.accepted = true } }
    FocusRing { shown: sideItem.activeFocus; gap: 0 }
    radius: PTheme.radius
    color: dropHighlight ? PTheme.accentSoft
           : selected ? PTheme.sidebarSelected : (mouse.containsMouse ? Qt.alpha(PTheme.sidebarSelected, 0.55) : "transparent")
    border.width: dropHighlight ? 1.5 : 0
    border.color: PTheme.accent

    // Glow bar on the selected item (themes that mark it with a fill only
    // leave it out)
    Rectangle {
        visible: sideItem.selected && PTheme.selectionStyle === "bar"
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
            name: sideItem.iconName
            size: 17
            color: sideItem.selected ? PTheme.accentText : PTheme.textSecondary
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            font.family: PTheme.fontFamily
            visible: !sideItem.editing
            text: sideItem.label
            font.pixelSize: PTheme.fontBody + 1
            font.weight: sideItem.selected ? Font.DemiBold : Font.Normal
            color: PTheme.text
            elide: Text.ElideRight
            width: sideItem.width - 80
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    Text {
        visible: sideItem.count >= 0
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: sideItem.count
        font.pixelSize: PTheme.fontSmall + 1
        font.family: PTheme.monoFamily
        color: sideItem.selected ? PTheme.accentText : PTheme.textTertiary
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (m) => m.button === Qt.RightButton ? sideItem.rightClicked(m.x, m.y) : sideItem.clicked()
        onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) sideItem.doubleClicked() }
    }

    // The name as a field while renaming: Return or clicking elsewhere keeps
    // it, Escape leaves the old name.
    Loader {
        active: sideItem.editing
        x: 37
        anchors.verticalCenter: parent.verticalCenter
        width: sideItem.width - 37 - 6
        sourceComponent: PTextField {
            id: field
            implicitHeight: 26
            leftPadding: 6
            property bool done: false
            text: sideItem.label
            Component.onCompleted: { forceActiveFocus(); selectAll() }
            function finish(keep) {
                if (done) return
                done = true
                keep ? sideItem.renamed(text) : sideItem.editCancelled()
            }
            Keys.onReturnPressed: finish(true)
            Keys.onEnterPressed: finish(true)
            Keys.onEscapePressed: finish(false)
            onActiveFocusChanged: if (!activeFocus) finish(true)
        }
    }
}
