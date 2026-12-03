import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

// Connection list: summary card, quick-connect bar and a sortable-looking table.
Rectangle {
    id: page
    property string section: "all"
    property string sectionTitle: qsTr("All connections")
    property string sectionIcon: "servers"
    signal openSession(string sessionId)
    signal editConnection(string connectionId)
    signal newConnection(string proto)

    color: PTheme.window

    // Column widths as fractions of the table width
    readonly property var columns: [
        { title: qsTr("Name"), w: 0.25 },
        { title: qsTr("Server"), w: 0.18 },
        { title: qsTr("User name"), w: 0.14 },
        { title: qsTr("Group"), w: 0.11 },
        { title: qsTr("Protocol"), w: 0.09 },
        { title: qsTr("Last connected"), w: 0.14 },
        { title: "", w: 0.09 },
    ]

    Rectangle {
        id: top
        width: parent.width
        height: 156
        color: PTheme.surface

        HeroCard {
            id: hero
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 20
            anchors.topMargin: 16
            iconName: page.sectionIcon
            title: page.sectionTitle
            subtitle: {
                let s = ConnectionList.count + (ConnectionList.count === 1 ? qsTr(" connection") : qsTr(" connections"))
                if (Sessions.count > 0) s += qsTr(" · Open sessions: ") + Sessions.count
                return s
            }
            PButton {
                text: qsTr("Import .rdp")
                iconName: "import"
                onClicked: importDialog.open()
            }
            PButton {
                kind: "primary"
                text: qsTr("New connection")
                iconName: "plus"
                onClicked: page.newConnection("vnc")
            }
        }

        // Quick connect
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 20
            anchors.bottomMargin: 16
            height: 42
            radius: 8
            color: PTheme.surfaceRaised
            border.color: quick.activeFocus ? PTheme.accent : PTheme.border
            border.width: quick.activeFocus ? 2 : 1

            PIcon {
                id: bolt
                name: "bolt"
                size: 16
                color: PTheme.accent
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
            }
            TextField {
                id: quick
                anchors.left: bolt.right
                anchors.right: quickButton.left
                anchors.leftMargin: 6
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                background: null
                font.pixelSize: PTheme.fontBody + 1
                color: PTheme.text
                placeholderTextColor: PTheme.textTertiary
                placeholderText: qsTr("Type an address: raspberrypi.local, vnc nas.lan:5901, user@pc:3389 or ssh user@server")
                onAccepted: page.quickConnect()
            }
            PButton {
                id: quickButton
                kind: "primary"
                text: qsTr("Connect")
                enabled: Object.keys(QuickConnect.parse(quick.text)).length > 0
                anchors.right: parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                onClicked: page.quickConnect()
            }
        }
    }

    function quickConnect() {
        const c = QuickConnect.parse(quick.text)
        if (!c.host) return
        const sid = Sessions.openQuick(c)
        quick.text = ""
        if (sid) page.openSession(sid)
    }

    function connect(connectionId) {
        const sid = Sessions.open(connectionId)
        if (sid) page.openSession(sid)
    }

    Rectangle { // line under the top area
        anchors.top: top.bottom
        width: parent.width; height: 1
        color: PTheme.border
    }

    // Table header
    Row {
        id: tableHeader
        anchors.top: top.bottom
        anchors.topMargin: 1
        x: 20
        width: parent.width - 40
        height: 36
        Repeater {
            model: page.columns
            Item {
                required property var modelData
                required property int index
                width: tableHeader.width * modelData.w
                height: tableHeader.height
                Text {
                    text: modelData.title
                    x: index === 0 ? 46 : 8
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: PTheme.fontBody
                    font.weight: Font.Medium
                    color: PTheme.textSecondary
                }
            }
        }
    }
    Rectangle {
        anchors.top: tableHeader.bottom
        width: parent.width; height: 1
        color: PTheme.border
    }

    ListView {
        id: list
        anchors.top: tableHeader.bottom
        anchors.topMargin: 6
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        clip: true
        model: ConnectionList
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        delegate: Rectangle {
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

            readonly property bool open: Sessions.count >= 0 && Sessions.isOpen(connectionId)

            width: list.width
            height: PTheme.rowHeight
            radius: 6
            color: rowMouse.containsMouse ? PTheme.rowHover : (index % 2 === 1 ? PTheme.rowAlt : "transparent")

            MouseArea {
                id: rowMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onDoubleClicked: page.connect(row.connectionId)
                onClicked: (mouse) => {
                    if (mouse.button === Qt.RightButton) {
                        menu.connectionId = row.connectionId
                        menu.favorite = row.favorite
                        menu.popup()
                    }
                }
            }

            Row {
                x: 6
                width: parent.width - 12
                height: parent.height

                // Name (with protocol icon, OS badge, open dot and favorite star)
                Item {
                    width: (list.width - 12) * page.columns[0].w
                    height: parent.height
                    PIcon {
                        id: protoIcon
                        name: row.proto === "rdp" ? "monitor" : (row.proto === "ssh" ? "terminal" : "vnc")
                        size: 18
                        color: PTheme.accent
                        x: 6
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        id: nameText
                        x: 40
                        width: Math.min(implicitWidth, parent.width - 40 - extras.width - 8)
                        text: row.name
                        elide: Text.ElideRight
                        font.pixelSize: PTheme.fontBody + 1
                        font.weight: Font.Medium
                        color: PTheme.text
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Row {
                        id: extras
                        spacing: 6
                        anchors.left: nameText.right
                        anchors.leftMargin: 7
                        anchors.verticalCenter: parent.verticalCenter
                        OsBadge { os: row.os; anchors.verticalCenter: parent.verticalCenter }
                        Rectangle {
                            visible: row.open
                            width: 8; height: 8; radius: 4
                            color: PTheme.success
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        PIcon {
                            visible: row.favorite
                            name: "star-fill"
                            size: 14
                            color: PTheme.accent
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }
                Cell { col: 1; text: row.serverLabel; mono: true }
                Cell { col: 2; text: row.userLabel || "—" }
                Cell { col: 3; text: row.group || "—"; color: PTheme.textSecondary }
                Cell { col: 4; text: row.proto.toUpperCase(); color: PTheme.textSecondary }
                Cell {
                    col: 5
                    text: row.open ? qsTr("Session open") : row.lastConnectedText
                    color: row.open ? PTheme.success : (row.lastConnectedText === "Never connected" ? PTheme.textTertiary : PTheme.text)
                }
                Item {
                    width: (list.width - 12) * page.columns[6].w
                    height: parent.height
                    PButton {
                        kind: "link"
                        text: row.open ? qsTr("Show") : qsTr("Connect")
                        anchors.verticalCenter: parent.verticalCenter
                        onClicked: page.connect(row.connectionId)
                    }
                }
            }
        }

        // Empty state
        Column {
            visible: list.count === 0
            anchors.centerIn: parent
            spacing: 10
            width: 380
            PIcon { name: "vnc"; size: 40; color: PTheme.textTertiary; anchors.horizontalCenter: parent.horizontalCenter }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: ConnectionList.search ? qsTr("No connections match “%1”.").arg(ConnectionList.search)
                                            : qsTr("No connections yet")
                font.pixelSize: PTheme.fontLarge
                font.weight: Font.DemiBold
                color: PTheme.text
            }
            Text {
                visible: !ConnectionList.search
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: qsTr("Type an address in the bar above to connect right away, or add a connection to keep its settings.")
                font.pixelSize: PTheme.fontBody
                color: PTheme.textSecondary
            }
        }
    }

    component Cell: Item {
        property int col
        property alias text: label.text
        property alias color: label.color
        property bool mono: false
        width: (list.width - 12) * page.columns[col].w
        height: parent.height
        Text {
            id: label
            x: 8
            width: parent.width - 12
            elide: Text.ElideRight
            anchors.verticalCenter: parent.verticalCenter
            font.pixelSize: mono ? PTheme.fontBody : PTheme.fontBody + 1
            font.family: mono ? PTheme.monoFamily : PTheme.fontFamily
            color: PTheme.text
        }
    }

    Menu {
        id: menu
        property string connectionId
        property bool favorite
        MenuItem { text: qsTr("Connect"); onTriggered: page.connect(menu.connectionId) }
        MenuItem { text: qsTr("Edit…"); onTriggered: page.editConnection(menu.connectionId) }
        MenuItem { text: qsTr("Duplicate"); onTriggered: Store.duplicate(menu.connectionId) }
        MenuItem {
            text: menu.favorite ? qsTr("Remove from favorites") : qsTr("Add to favorites")
            onTriggered: Store.toggleFavorite(menu.connectionId)
        }
        MenuItem {
            text: qsTr("Export .rdp…")
            enabled: Store.get(menu.connectionId).proto === "rdp"
            onTriggered: { exportDialog.connectionId = menu.connectionId; exportDialog.open() }
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Delete")
            onTriggered: { deleteConfirm.connectionId = menu.connectionId; deleteConfirm.open() }
        }
    }

    FileDialog {
        id: importDialog
        title: qsTr("Import Remote Desktop file")
        nameFilters: [qsTr("Remote Desktop files (*.rdp)")]
        onAccepted: Store.importRdpFile(selectedFile)
    }

    FileDialog {
        id: exportDialog
        property string connectionId
        title: qsTr("Export Remote Desktop file")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "rdp"
        nameFilters: [qsTr("Remote Desktop files (*.rdp)")]
        onAccepted: Store.exportRdpFile(connectionId, selectedFile)
    }

    MessageDialog {
        id: deleteConfirm
        property string connectionId
        text: qsTr("Delete “%1”?").arg(Store.get(connectionId).name || "")
        informativeText: qsTr("The connection and its saved password are removed from this computer.")
        buttons: MessageDialog.Cancel | MessageDialog.Ok
        onButtonClicked: (button) => {
            if (button === MessageDialog.Ok) {
                Credentials.removePassword(connectionId)
                Store.remove(connectionId)
            }
        }
    }
}
