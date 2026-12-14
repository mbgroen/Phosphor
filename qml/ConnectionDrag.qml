import QtQuick
import QtQuick.Controls.Basic

// What follows the pointer while you drag a connection onto a group in the
// sidebar: a small label with its name. It lives in the window's overlay so
// it can leave the list it came from.
Rectangle {
    id: ghost
    required property string connectionId
    required property string name
    required property string proto
    parent: Overlay.overlay
    visible: Drag.active
    z: 1000
    width: Math.min(260, label.implicitWidth + 44)
    height: 30
    radius: 15
    color: PTheme.surfaceRaised
    border.color: PTheme.accent
    border.width: 1.5
    opacity: 0.95

    Drag.keys: ["phosphor-connection"]
    Drag.source: ghost
    Drag.hotSpot: Qt.point(14, height / 2)

    Row {
        x: 10
        anchors.verticalCenter: parent.verticalCenter
        spacing: 6
        PIcon { name: PTheme.protoIcon(ghost.proto); size: 14; color: PTheme.protoColor(ghost.proto); anchors.verticalCenter: parent.verticalCenter }
        Text {
            font.family: PTheme.fontFamily
            id: label
            text: ghost.name
            width: Math.min(implicitWidth, 260 - 44)
            elide: Text.ElideRight
            font.pixelSize: PTheme.fontBody
            font.weight: Font.DemiBold
            color: PTheme.text
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    // Put it under the pointer when the button goes down, so dragging moves
    // it from there.
    function place(from, x, y) {
        const p = from.mapToItem(parent, x, y)
        ghost.x = p.x - Drag.hotSpot.x
        ghost.y = p.y - Drag.hotSpot.y
    }
    // Started by the MouseArea once the pointer moved far enough. Drag.active
    // isn't bound to it: the MouseArea ends its drag before it reports the
    // release, and the drop has to happen while the drag is still on.
    function begin() { Drag.active = true }
    // The button is let go: drop on the group under it, if any.
    function finish(drop) {
        if (!Drag.active) return
        if (drop) Drag.drop()
        Drag.active = false
    }
}
