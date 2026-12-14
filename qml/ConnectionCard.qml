import QtQuick
import QtQuick.Controls.Basic

// A saved connection as a card: a picture of the remote screen from the last
// session (or a "glass" placeholder), whether it's reachable right now, and
// one click to connect.
Item {
    id: card
    required property int index
    required property string connectionId
    required property string name
    required property string proto
    required property string serverLabel
    required property string userLabel
    required property string os
    required property bool favorite
    required property string lastConnectedText
    required property string reachable
    required property string preview
    property bool topMatch: false
    // The keyboard is on this card (arrow keys in the grid).
    property bool focused: false
    signal activated()

    Accessible.role: Accessible.ListItem
    Accessible.name: card.name + ", " + card.proto.toUpperCase() + ", "
                     + (card.live ? qsTr("live now") : card.reachable === "online" ? qsTr("online")
                        : card.reachable === "offline" ? qsTr("offline") : "")
                     + (card.favorite ? ", " + qsTr("favorite") : "")
    Accessible.description: (card.userLabel ? card.userLabel + "@" : "") + card.serverLabel
    Accessible.onPressAction: card.activated()
    signal menuRequested(Item item, real x, real y)

    readonly property bool live: Sessions.count >= 0 && Sessions.isOpen(connectionId)
    readonly property bool hovered: mouse.containsMouse || moreMouse.containsMouse || starMouse.containsMouse

    Rectangle {
        id: body
        anchors.fill: parent
        anchors.margins: 8
        radius: PTheme.radiusLarge
        color: PTheme.card
        border.color: card.topMatch || card.hovered ? PTheme.accent : PTheme.border
        border.width: card.topMatch ? 1.5 : 1
        Behavior on border.color { ColorAnimation { duration: 120 } }
        FocusRing { shown: card.focused; cornerRadius: PTheme.radiusLarge; gap: 1 }

        // Screen
        Rectangle {
            id: screen
            x: 6; y: 6
            width: parent.width - 12
            height: parent.height - 12 - info.height
            radius: PTheme.radius
            color: PTheme.screen
            clip: true

            Image {
                id: shot
                anchors.fill: parent
                source: card.preview
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: false
                visible: status === Image.Ready
                opacity: card.live ? 1 : 0.92
            }
            Image { // scanlines over everything: the phosphor look
                visible: PTheme.scanlines
                anchors.fill: parent
                source: Qt.resolvedUrl("icons/scanlines.svg")
                fillMode: Image.Tile
                sourceSize: Qt.size(4, 3)
                smooth: false
            }
            // Placeholder glyph when there is no picture yet
            Column {
                visible: !shot.visible
                anchors.centerIn: parent
                spacing: 8
                Item {
                    width: 52; height: 52
                    anchors.horizontalCenter: parent.horizontalCenter
                    Rectangle {
                        anchors.centerIn: parent
                        width: 52; height: 52; radius: 26
                        color: Qt.alpha(PTheme.protoColor(card.proto, true), 0.10)
                    }
                    PIcon {
                        anchors.centerIn: parent
                        name: PTheme.protoIcon(card.proto)
                        size: 26
                        color: PTheme.protoColor(card.proto, true)
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: card.serverLabel
                    font.pixelSize: PTheme.fontSmall
                    font.family: PTheme.monoFamily
                    color: Qt.alpha(PTheme.protoColor(card.proto, true), 0.65)
                }
            }

            // Protocol tag
            Rectangle {
                x: 8; y: 8
                width: tag.implicitWidth + 12; height: 19
                radius: 5
                color: Qt.rgba(0, 0, 0, 0.55)
                Text {
                    font.family: PTheme.fontFamily
                    id: tag
                    anchors.centerIn: parent
                    text: card.proto.toUpperCase()
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    font.letterSpacing: 0.6
                    color: PTheme.protoColor(card.proto, true)
                }
            }

            // Reachability / live state
            Rectangle {
                x: 8
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                visible: card.live || card.reachable !== "unknown"
                width: stateRow.implicitWidth + 14; height: 20
                radius: 10
                color: Qt.rgba(0, 0, 0, 0.55)
                Row {
                    id: stateRow
                    anchors.centerIn: parent
                    spacing: 5
                    // Live: the accent with a ring round it, so it differs
                    // from "Online" by shape too, not only by its green.
                    Item {
                        width: 9; height: 9
                        anchors.verticalCenter: parent.verticalCenter
                        Rectangle {
                            anchors.centerIn: parent
                            visible: card.live
                            width: 9; height: 9; radius: 4.5
                            color: "transparent"
                            border.width: 1.5
                            border.color: PTheme.glow
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: card.live ? 4 : 7; height: width; radius: width / 2
                            color: card.live ? PTheme.glow : (card.reachable === "online" ? PTheme.online : PTheme.offline)
                        }
                    }
                    Text {
                        font.family: PTheme.fontFamily
                        text: card.live ? qsTr("Live now") : (card.reachable === "online" ? qsTr("Online") : qsTr("Offline"))
                        font.pixelSize: 10
                        font.weight: Font.Medium
                        color: "#E6ECEA"
                    }
                }
            }

            // Hover: connect
            Rectangle {
                anchors.fill: parent
                color: Qt.rgba(0, 0, 0, 0.45)
                opacity: mouse.containsMouse ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 120 } }
                Rectangle {
                    anchors.centerIn: parent
                    width: connectRow.implicitWidth + 28; height: 34
                    radius: 17
                    color: PTheme.accent
                    Row {
                        id: connectRow
                        anchors.centerIn: parent
                        spacing: 6
                        Text {
                            font.family: PTheme.fontFamily
                            text: card.live ? qsTr("Show") : qsTr("Connect")
                            font.pixelSize: PTheme.fontBody
                            font.weight: Font.DemiBold
                            color: PTheme.onAccent
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        PIcon { name: "play"; size: 15; color: PTheme.onAccent; anchors.verticalCenter: parent.verticalCenter }
                    }
                }
            }
        }

        // Name and address
        Item {
            id: info
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 66
            Column {
                x: 12
                y: 10
                width: parent.width - 52
                spacing: 3
                Row {
                    width: parent.width
                    spacing: 6
                    Text {
                        font.family: PTheme.fontFamily
                        id: nameText
                        width: Math.min(implicitWidth, parent.width - osBadge.width - 6)
                        text: card.name
                        elide: Text.ElideRight
                        font.pixelSize: PTheme.fontBody + 1
                        font.weight: Font.DemiBold
                        color: PTheme.text
                    }
                    OsBadge { id: osBadge; os: card.os; anchors.verticalCenter: parent.verticalCenter }
                }
                Text {
                    width: parent.width
                    text: (card.userLabel ? card.userLabel + "@" : "") + card.serverLabel
                    elide: Text.ElideMiddle
                    font.pixelSize: PTheme.fontSmall + 1
                    font.family: PTheme.monoFamily
                    color: PTheme.textSecondary
                }
                Text {
                    font.family: PTheme.fontFamily
                    width: parent.width
                    text: card.lastConnectedText
                    elide: Text.ElideRight
                    font.pixelSize: PTheme.fontSmall
                    color: PTheme.textTertiary
                }
            }
            Rectangle {
                id: more
                anchors.right: parent.right
                anchors.rightMargin: 8
                y: 10
                width: 28; height: 28
                radius: 6
                Accessible.role: Accessible.ButtonMenu
                Accessible.name: qsTr("More for %1").arg(card.name)
                color: moreMouse.containsMouse ? PTheme.rowHover : "transparent"
                PIcon { anchors.centerIn: parent; name: "more"; size: 16; color: PTheme.textSecondary }
                MouseArea {
                    id: moreMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: card.menuRequested(more, 0, more.height + 2)
                }
            }
        }

        MouseArea {
            id: mouse
            anchors.fill: screen
            hoverEnabled: true
            cursorShape: drag.active ? Qt.ClosedHandCursor : Qt.PointingHandCursor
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
            onClicked: (m) => { if (dragged) return; m.button === Qt.RightButton ? card.menuRequested(screen, m.x, m.y) : card.activated() }
        }
        // Favorite: above the picture's click area, so it stars instead of connecting
        Rectangle {
            anchors.right: screen.right
            anchors.top: screen.top
            anchors.margins: 6
            width: 26; height: 26; radius: 13
            visible: card.favorite || card.hovered
            color: starMouse.containsMouse ? Qt.rgba(0, 0, 0, 0.7) : Qt.rgba(0, 0, 0, 0.45)
            PIcon {
                anchors.centerIn: parent
                name: card.favorite ? "star-fill" : "star"
                size: 14
                color: card.favorite ? PTheme.star : "#E6ECEA"
            }
            MouseArea {
                id: starMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: Store.toggleFavorite(card.connectionId)
            }
            ToolTip.visible: starMouse.containsMouse
            ToolTip.delay: 500
            ToolTip.text: card.favorite ? qsTr("Remove from favorites") : qsTr("Add to favorites")
        }

        MouseArea {
            id: infoMouse
            anchors.fill: info
            anchors.rightMargin: 40
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            drag.target: ghost
            drag.threshold: 8
            preventStealing: true
            property bool dragged: false
            drag.onActiveChanged: if (drag.active) { dragged = true; ghost.begin() }
            onPressed: (m) => { dragged = false; ghost.place(infoMouse, m.x, m.y) }
            onReleased: ghost.finish(true)
            onCanceled: ghost.finish(false)
            cursorShape: Qt.PointingHandCursor
            // One click connects here too, the same as on the picture.
            onClicked: (m) => { if (dragged) return; m.button === Qt.RightButton ? card.menuRequested(info, m.x, m.y) : card.activated() }
        }
    }

    ConnectionDrag {
        id: ghost
        connectionId: card.connectionId
        name: card.name
        proto: card.proto
    }
}
