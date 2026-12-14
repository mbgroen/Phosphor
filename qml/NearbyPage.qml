import QtQuick
import QtQuick.Controls.Basic
import "Systems.js" as Systems

// Computers on the local network that offer screen sharing (VNC), Remote
// Desktop or SSH, found over Bonjour/mDNS. One click connects, with the
// settings that suit the kind of computer it is; the connection is saved so
// it's there next time.
Rectangle {
    id: page
    color: PTheme.window
    signal openSession(string sessionId)

    function serviceTitle(proto) {
        return proto === "vnc" ? qsTr("Screen Sharing") : proto === "rdp" ? qsTr("Remote Desktop") : qsTr("Terminal")
    }

    function connectTo(machine, service) {
        let c = Store.newConnection(service.proto)
        c.name = machine.name
        c.host = machine.host
        c.port = service.port === Store.defaultPort(service.proto) ? 0 : service.port
        c = Systems.apply(c, machine.system || "unknown")
        const sid = Sessions.openQuick(c)
        if (sid) page.openSession(sid)
    }

    Item {
        id: top
        x: 28
        y: 22
        width: parent.width - 56
        height: 58
        Column {
            spacing: 4
            Text {
                font.family: PTheme.fontFamily
                text: qsTr("Nearby")
                font.pixelSize: PTheme.fontDisplay
                font.weight: Font.Bold
                color: PTheme.text
            }
            Row {
                spacing: 8
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 7; height: 7; radius: 3.5
                    color: PTheme.accent
                    visible: Nearby.searching
                    SequentialAnimation on opacity {
                        running: Nearby.searching
                        loops: Animation.Infinite
                        NumberAnimation { from: 1; to: 0.25; duration: 600 }
                        NumberAnimation { from: 0.25; to: 1; duration: 600 }
                    }
                }
                Text {
                    font.family: PTheme.fontFamily
                    text: Nearby.searching ? qsTr("Looking for computers on your network…")
                                           : qsTr("Computers on your network you can connect to")
                    font.pixelSize: PTheme.fontBody
                    color: PTheme.textSecondary
                }
            }
        }
        PButton {
            anchors.right: parent.right
            anchors.top: parent.top
            text: qsTr("Look again")
            iconName: "refresh"
            enabled: !Nearby.searching
            onClicked: Nearby.refresh()
        }
    }

    GridView {
        id: grid
        anchors.top: top.bottom
        anchors.topMargin: 14
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        clip: true
        model: Nearby
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        readonly property int columns: Math.max(1, Math.floor(width / 300))
        cellWidth: Math.floor(width / columns)
        cellHeight: 168

        delegate: Item {
            id: machine
            required property string name
            required property string host
            required property string address
            required property string system
            required property var services
            width: grid.cellWidth
            height: grid.cellHeight

            Rectangle {
                anchors.fill: parent
                anchors.margins: 8
                radius: PTheme.radiusLarge
                color: PTheme.card
                border.color: hover.hovered ? PTheme.accent : PTheme.border
                Behavior on border.color { ColorAnimation { duration: 120 } }
                HoverHandler { id: hover }

                Row {
                    x: 16; y: 16
                    width: parent.width - 32
                    spacing: 12
                    Rectangle {
                        width: 44; height: 44; radius: 22
                        color: Qt.alpha(PTheme.accent, 0.10)
                        PIcon {
                            anchors.centerIn: parent
                            name: machine.services.length && machine.services[0].proto === "ssh" ? "terminal" : "monitor"
                            size: 22
                            color: PTheme.accent
                        }
                    }
                    Column {
                        width: parent.width - 56
                        spacing: 3
                        Row {
                            spacing: 6
                            width: parent.width
                            Text {
                                font.family: PTheme.fontFamily
                                width: Math.min(implicitWidth, parent.width - badge.width - 6)
                                text: machine.name
                                elide: Text.ElideRight
                                font.pixelSize: PTheme.fontLarge
                                font.weight: Font.DemiBold
                                color: PTheme.text
                            }
                            OsBadge { id: badge; os: machine.system; anchors.verticalCenter: parent.verticalCenter }
                        }
                        Text {
                            width: parent.width
                            text: machine.address ? machine.host + " · " + machine.address : machine.host
                            elide: Text.ElideMiddle
                            font.pixelSize: PTheme.fontSmall + 1
                            font.family: PTheme.monoFamily
                            color: PTheme.textTertiary
                        }
                    }
                }

                // One button per way in, the best one first.
                Flow {
                    x: 16
                    width: parent.width - 32
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 16
                    spacing: 8
                    Repeater {
                        model: machine.services
                        PButton {
                            required property var modelData
                            required property int index
                            kind: index === 0 ? "primary" : "secondary"
                            text: page.serviceTitle(modelData.proto)
                            iconName: PTheme.protoIcon(modelData.proto)
                            onClicked: page.connectTo(machine, modelData)
                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: modelData.proto.toUpperCase() + qsTr(", port %1").arg(modelData.port)
                        }
                    }
                }
            }
        }
    }

    // Nothing found (yet)
    Column {
        visible: Nearby.count === 0
        anchors.centerIn: parent
        width: Math.min(440, parent.width - 80)
        spacing: 10
        PIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: "nearby"
            size: 34
            color: PTheme.textTertiary
        }
        Text {
            font.family: PTheme.fontFamily
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: Nearby.searching ? qsTr("Looking around…") : qsTr("No computers found")
            font.pixelSize: PTheme.fontLarge + 1
            font.weight: Font.DemiBold
            color: PTheme.text
        }
        Text {
            font.family: PTheme.fontFamily
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: !Nearby.searching
            text: qsTr("Computers show up here when they announce Screen Sharing, Remote Desktop or SSH on the network, as Macs do when sharing is on. You can always type an address on the connections page.")
            font.pixelSize: PTheme.fontBody
            color: PTheme.textSecondary
        }
    }
}
