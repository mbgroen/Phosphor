import QtQuick
import QtQuick.Controls.Basic

// A saved connection as a compact row, for people with many machines.
Rectangle {
    id: row
    required property int index
    required property string connectionId
    required property string name
    required property string proto
    required property string serverLabel
    required property string userLabel
    required property string group
    required property string os
    required property bool favorite
    required property string lastConnectedText
    required property string reachable
    property bool topMatch: false
    // The keyboard is on this row (arrow keys in the list).
    property bool focused: false
    signal activated()

    Accessible.role: Accessible.ListItem
    Accessible.name: row.name + ", " + row.proto.toUpperCase() + ", "
                     + (row.live ? qsTr("live now") : row.reachable === "online" ? qsTr("online")
                        : row.reachable === "offline" ? qsTr("offline") : "")
                     + (row.favorite ? ", " + qsTr("favorite") : "")
    Accessible.description: (row.userLabel ? row.userLabel + "@" : "") + row.serverLabel
    Accessible.onPressAction: row.activated()
    FocusRing { shown: row.focused; gap: 0 }
    signal editRequested()
    signal menuRequested(Item item, real x, real y)

    readonly property bool live: Sessions.count >= 0 && Sessions.isOpen(connectionId)
    readonly property bool hovered: mouse.containsMouse || actions.hovered || starMouse.containsMouse

    height: PTheme.rowHeight + 4
    radius: PTheme.radius
    color: hovered ? PTheme.rowHover : (topMatch ? PTheme.accentSoft : "transparent")
    border.color: topMatch ? Qt.alpha(PTheme.accent, 0.6) : "transparent"

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        // Drag it onto a group in the sidebar.
        drag.target: ghost
        drag.threshold: 8
        preventStealing: true
        property bool dragged: false
        drag.onActiveChanged: if (drag.active) { dragged = true; ghost.begin() }
        onPressed: (m) => { dragged = false; ghost.place(mouse, m.x, m.y) }
        onReleased: ghost.finish(true)
        onCanceled: ghost.finish(false)
        onDoubleClicked: row.activated()
        onClicked: (m) => { if (!dragged && m.button === Qt.RightButton) row.menuRequested(row, m.x, m.y) }
    }

    ConnectionDrag {
        id: ghost
        connectionId: row.connectionId
        name: row.name
        proto: row.proto
    }

    // State dot + protocol glyph
    Rectangle {
        id: dot
        x: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 8; height: 8; radius: 4
        color: row.live ? PTheme.accent : row.reachable === "online" ? PTheme.success
             : row.reachable === "offline" ? PTheme.textTertiary : "transparent"
        border.color: row.reachable === "unknown" && !row.live ? PTheme.borderStrong : "transparent"
        ToolTip.visible: dotMouse.containsMouse
        ToolTip.text: row.live ? qsTr("Live now") : row.reachable === "online" ? qsTr("Online")
                    : row.reachable === "offline" ? qsTr("Not reachable") : qsTr("Checking…")
        MouseArea { id: dotMouse; anchors.fill: parent; anchors.margins: -4; hoverEnabled: true }
    }
    Rectangle {
        id: glyph
        anchors.left: dot.right
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 30; height: 30; radius: 8
        color: Qt.alpha(PTheme.protoColor(row.proto), 0.12)
        PIcon { anchors.centerIn: parent; name: PTheme.protoIcon(row.proto); size: 17; color: PTheme.protoColor(row.proto) }
    }

    Row {
        anchors.left: glyph.right
        anchors.leftMargin: 12
        anchors.right: actions.left
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 12
        readonly property real flexible: width - 3 * spacing

        Row {
            width: parent.flexible * 0.34
            spacing: 6
            Text {
                font.family: PTheme.fontFamily
                width: Math.min(implicitWidth, parent.width - badges.width - 6)
                text: row.name
                elide: Text.ElideRight
                font.pixelSize: PTheme.fontBody + 1
                font.weight: Font.DemiBold
                color: PTheme.text
                anchors.verticalCenter: parent.verticalCenter
            }
            Row {
                id: badges
                spacing: 5
                anchors.verticalCenter: parent.verticalCenter
                OsBadge { os: row.os; anchors.verticalCenter: parent.verticalCenter }
                // Click to star or unstar; the outline shows while hovering.
                Item {
                    width: 20; height: 20
                    visible: row.favorite || row.hovered
                    anchors.verticalCenter: parent.verticalCenter
                    PIcon {
                        anchors.centerIn: parent
                        name: row.favorite ? "star-fill" : "star"
                        size: 14
                        color: row.favorite ? "#E8B93A" : (starMouse.containsMouse ? PTheme.text : PTheme.textTertiary)
                    }
                    MouseArea {
                        id: starMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: Store.toggleFavorite(row.connectionId)
                    }
                    ToolTip.visible: starMouse.containsMouse
                    ToolTip.delay: 500
                    ToolTip.text: row.favorite ? qsTr("Remove from favorites") : qsTr("Add to favorites")
                }
            }
        }
        Text {
            width: parent.flexible * 0.30
            text: (row.userLabel ? row.userLabel + "@" : "") + row.serverLabel
            elide: Text.ElideMiddle
            font.pixelSize: PTheme.fontBody
            font.family: PTheme.monoFamily
            color: PTheme.textSecondary
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            font.family: PTheme.fontFamily
            width: parent.flexible * 0.14
            text: row.group
            elide: Text.ElideRight
            font.pixelSize: PTheme.fontBody
            color: PTheme.textTertiary
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            font.family: PTheme.fontFamily
            width: parent.flexible * 0.22
            text: row.live ? qsTr("Live now") : row.lastConnectedText
            elide: Text.ElideRight
            font.pixelSize: PTheme.fontBody
            color: row.live ? PTheme.accent : PTheme.textTertiary
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    // Actions, shown on hover
    Row {
        id: actions
        property bool hovered: editMouse.containsMouse || moreMouse.containsMouse || goMouse.containsMouse
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4
        opacity: row.hovered || row.topMatch || row.focused ? 1 : 0
        Rectangle {
            width: 28; height: 28; radius: 6
            color: editMouse.containsMouse ? PTheme.surfaceRaised : "transparent"
            anchors.verticalCenter: parent.verticalCenter
            PIcon { anchors.centerIn: parent; name: "pencil"; size: 15; color: PTheme.textSecondary }
            MouseArea { id: editMouse; anchors.fill: parent; hoverEnabled: true; onClicked: row.editRequested() }
            ToolTip.visible: editMouse.containsMouse
            ToolTip.delay: 500
            ToolTip.text: qsTr("Edit")
        }
        Rectangle {
            id: moreButton
            width: 28; height: 28; radius: 6
            color: moreMouse.containsMouse ? PTheme.surfaceRaised : "transparent"
            anchors.verticalCenter: parent.verticalCenter
            PIcon { anchors.centerIn: parent; name: "more"; size: 16; color: PTheme.textSecondary }
            MouseArea { id: moreMouse; anchors.fill: parent; hoverEnabled: true; onClicked: row.menuRequested(moreButton, 0, moreButton.height + 2) }
        }
        Rectangle {
            width: goRow.implicitWidth + 20; height: 28
            radius: 14
            color: goMouse.containsMouse ? PTheme.accentHover : PTheme.accent
            anchors.verticalCenter: parent.verticalCenter
            Row {
                id: goRow
                anchors.centerIn: parent
                spacing: 5
                Text {
                    font.family: PTheme.fontFamily
                    text: row.live ? qsTr("Show") : qsTr("Connect")
                    font.pixelSize: PTheme.fontBody
                    font.weight: Font.DemiBold
                    color: PTheme.onAccent
                    anchors.verticalCenter: parent.verticalCenter
                }
                PIcon { name: "play"; size: 14; color: PTheme.onAccent; anchors.verticalCenter: parent.verticalCenter }
            }
            MouseArea { id: goMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: row.activated() }
        }
    }
}
