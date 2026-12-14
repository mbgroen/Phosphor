import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

// The home screen: one bar that both finds saved connections and connects to
// a typed address, protocol filters, and the connections as cards or a list.
Rectangle {
    id: page
    property string section: "all"
    signal openSession(string sessionId)
    signal editConnection(string connectionId)
    signal newConnection(string proto, var prefill)
    signal showHistory()
    signal exportConnections(var ids)
    signal importConnections(url file)
    // A group was just made for a connection; its name is typed in the sidebar.
    signal renameGroupRequested(string name)
    // A command typed in the bar ("settings", "log", …); Main runs it.
    signal commandRequested(string key)
    // A connection went to another group: Main offers Undo.
    signal movedToGroup(string connectionId, string from, string to)

    // What the bar can do besides finding and connecting. Words are what
    // you might type; matching is on the start of any of them.
    readonly property var commands: [
        { k: "new", t: qsTr("New connection"), w: qsTr("new add create connection") },
        { k: "log", t: qsTr("Session log"), w: qsTr("session log history past") },
        { k: "settings", t: qsTr("Settings"), w: qsTr("settings preferences options appearance sync updates") },
        { k: "import", t: qsTr("Import or open a file"), w: qsTr("import open file rdp vv phr") },
        { k: "export", t: qsTr("Export connections"), w: qsTr("export share backup") },
        { k: "nearby", t: qsTr("Nearby computers"), w: qsTr("nearby network scan discover") },
        { k: "shortcuts", t: qsTr("Keyboard shortcuts"), w: qsTr("keyboard shortcuts keys help") },
        { k: "cards", t: qsTr("Show as cards"), w: qsTr("cards grid view") },
        { k: "list", t: qsTr("Show as a list"), w: qsTr("list view rows") }
    ]
    readonly property var matchedCommands: {
        const q = query.toLowerCase()
        if (q.length < 2 || looksLikeAddress) return []
        return commands.filter(c => c.t.toLowerCase().startsWith(q)
                                    || c.w.split(" ").some(w => w.startsWith(q))).slice(0, 2)
    }
    function runCommand(key) { command.text = ""; command.focus = false; page.commandRequested(key) }

    // A file dropped on the list: connections (.phr), a Remote Desktop
    // file (.rdp) or a virtual machine console (.vv).
    function openFile(file) {
        const name = String(file).toLowerCase()
        if (name.endsWith(".phr")) {
            page.importConnections(file)
        } else if (name.endsWith(".vv")) {
            // A console file carries a one-time password: open it now.
            const sid = Sessions.openConsoleFile(file)
            if (sid) page.openSession(sid)
            else { fileError.text = Sessions.lastError(); fileError.open() }
        } else if (name.endsWith(".rdp")) {
            Store.importRdpFile(file)
        }
    }

    color: PTheme.window

    readonly property string title: section === "favorites" ? qsTr("Favorites")
                                  : section === "recent" ? qsTr("Recently used")
                                  : section.startsWith("group:") ? section.substring(6)
                                  : qsTr("All connections")
    readonly property string query: command.text.trim()
    readonly property var parsed: query.length > 0 ? QuickConnect.parse(query) : ({})
    readonly property bool looksLikeAddress: parsed.host !== undefined && /[.:@\/\\]|^(vnc|rdp|ssh|spice)\s/i.test(query)
    readonly property bool cards: Prefs.view === "cards"
    // The "Online" chip is what leaves this section empty.
    readonly property bool offlineHidden: Prefs.onlineOnly && ConnectionList.count === 0 && ConnectionList.hiddenOffline > 0

    function focusSearch() { command.forceActiveFocus(); command.selectAll() }

    // Keyboard on the cards or the list: arrow keys move (the view does
    // that), Return connects, Space stars, the Menu key, Shift+F10 or
    // ⌘⌫ opens the connection's menu, Escape goes back to the bar, and Up
    // from the first one too.
    function viewKeys(view, e) {
        const item = view.currentItem
        if (!item) return
        if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { page.connect(item.connectionId); e.accepted = true }
        else if (e.key === Qt.Key_Space) { Store.toggleFavorite(item.connectionId); e.accepted = true }
        else if (e.key === Qt.Key_Menu || (e.key === Qt.Key_F10 && (e.modifiers & Qt.ShiftModifier))
                 || (e.key === Qt.Key_Backspace && (e.modifiers & (Qt.MetaModifier | Qt.ControlModifier)))
                 || e.key === Qt.Key_Delete) {
            page.showMenu(item.connectionId, item.favorite, item, 16, 16); e.accepted = true
        }
        else if (e.key === Qt.Key_Escape) { focusSearch(); e.accepted = true }
        else if (e.key === Qt.Key_Up && (view === list ? view.currentIndex === 0 : view.currentIndex < grid.columns)) { focusSearch(); e.accepted = true }
    }
    function focusConnections() {
        const v = cards ? grid : list
        if (v.count === 0) return
        if (v.currentIndex < 0) v.currentIndex = 0
        v.forceActiveFocus()
    }

    function connect(connectionId) {
        const sid = Sessions.open(connectionId)
        if (sid) page.openSession(sid)
    }
    function connectTyped() {
        if (!parsed.host) return
        const sid = Sessions.openQuick(parsed)
        command.text = ""
        if (sid) page.openSession(sid)
    }
    // Enter: the best saved match, else a command it names, else the typed address.
    function commit() {
        if (ConnectionList.count > 0) { const id = ConnectionList.idAt(0); command.text = ""; connect(id) }
        else if (matchedCommands.length > 0) runCommand(matchedCommands[0].k)   // never for an address
        else connectTyped()
    }
    // After the menu has closed: moving changes the list of groups, which
    // rebuilds the submenu's items while it's still closing otherwise.
    // group null = a new group, named in the sidebar.
    function moveLater(connectionId, group) {
        Qt.callLater(() => {
            if (group === null) {
                const g = Store.addGroup()
                Store.moveToGroup(connectionId, g)
                page.renameGroupRequested(g)
            } else {
                const from = Store.get(connectionId).group || ""
                if (from === group) return
                Store.moveToGroup(connectionId, group)
                page.movedToGroup(connectionId, from, group)
            }
        })
    }
    function showMenu(connectionId, favorite, item, x, y) {
        connectionMenu.connectionId = connectionId
        connectionMenu.favorite = favorite
        connectionMenu.group = Store.get(connectionId).group || ""
        // Tick the group it's in. Set here rather than bound: ticking an
        // item (by clicking it, or through accessibility) replaces a binding.
        for (let i = 0; i < moveMenu.count; ++i) {
            const it = moveMenu.itemAt(i)
            if (it && it.groupName !== undefined) it.checked = it.groupName === connectionMenu.group
        }
        connectionMenu.popup(item, x, y)
    }

    Column {
        id: top
        x: 28
        y: 22
        width: parent.width - 56
        spacing: 16

        // A new version: ready to install (when Phosphor quits, or now with
        // Restart), or, where Phosphor can't install it itself, a link to it.
        Rectangle {
            id: updateBanner
            visible: Updates.showUpdate
            readonly property bool ready: Updates.state === "ready"
            width: parent.width
            height: 44
            radius: PTheme.radius
            color: PTheme.accentSoft
            border.color: Qt.alpha(PTheme.accent, 0.35)
            PIcon {
                id: updateIcon
                x: 14
                anchors.verticalCenter: parent.verticalCenter
                name: updateBanner.ready ? "refresh" : "download"
                size: 17
                color: PTheme.accent
            }
            Text {
                font.family: PTheme.fontFamily
                anchors.left: updateIcon.right
                anchors.leftMargin: 10
                anchors.right: updateActions.left
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                text: !updateBanner.ready ? qsTr("Phosphor %1 is available.").arg(Updates.latestVersion)
                      : Sessions.count > 0 ? qsTr("Phosphor %1 is ready. It's installed when you quit Phosphor.").arg(Updates.latestVersion)
                      : qsTr("Phosphor %1 is ready to install.").arg(Updates.latestVersion)
                font.pixelSize: PTheme.fontBody
                color: PTheme.text
            }
            Row {
                id: updateActions
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                PButton {
                    kind: "link"
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("What's New")
                    onClicked: Qt.openUrlExternally(Updates.releasePage)
                }
                PButton {
                    kind: "link"
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Skip This Version")
                    onClicked: Updates.skipVersion()
                }
                Item { width: 4; height: 1 }
                // Restarting would end the open sessions: then it waits for quitting.
                PButton {
                    visible: !updateBanner.ready || Sessions.count === 0
                    kind: "primary"
                    anchors.verticalCenter: parent.verticalCenter
                    text: updateBanner.ready ? qsTr("Restart to Update") : qsTr("Download")
                    onClicked: updateBanner.ready ? Updates.restartToUpdate() : Qt.openUrlExternally(Updates.releasePage)
                }
            }
        }

        // Title row
        Item {
            width: parent.width
            height: 32
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10
                Text {
                    font.family: PTheme.fontFamily
                    text: page.title
                    font.pixelSize: PTheme.fontDisplay
                    font.weight: Font.Bold
                    color: PTheme.text
                    anchors.baseline: parent.children[1].baseline
                }
                // The total is in the sidebar and on the All chip already;
                // here only how many a filter leaves.
                Text {
                    font.family: PTheme.fontFamily
                    visible: page.query.length > 0 || ConnectionList.proto !== "" || Prefs.onlineOnly
                    text: qsTr("%1 shown").arg(ConnectionList.count)
                    font.pixelSize: PTheme.fontBody
                    color: PTheme.textTertiary
                }
            }
            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                // Recently used: empty it, or see every session in the log.
                PButton {
                    visible: page.section === "recent"
                    iconName: "history"
                    text: qsTr("Session log")
                    onClicked: page.showHistory()
                }
                PButton {
                    visible: page.section === "recent"
                    text: qsTr("Clear")
                    enabled: Store.recentCount > 0
                    onClicked: Store.clearRecent()
                }
                IconButton {
                    iconName: "import"
                    tip: qsTr("Import connections (.phr) or a .rdp file, or open a virtual machine console (.vv)")
                    onClicked: importDialog.open()
                }
                IconButton {
                    iconName: "export"
                    tip: qsTr("Export connections (.phr)")
                    enabled: Store.count > 0
                    onClicked: page.exportConnections([])
                }
                // Cards / list
                Rectangle {
                    width: 68; height: 30
                    radius: PTheme.radius
                    color: PTheme.surface
                    border.color: PTheme.border
                    Row {
                        anchors.centerIn: parent
                        spacing: 2
                        Repeater {
                            model: [{ k: "cards", i: "grid", t: qsTr("Cards") }, { k: "list", i: "list", t: qsTr("List") }]
                            Rectangle {
                                required property var modelData
                                readonly property bool on: Prefs.view === modelData.k
                                width: 31; height: 24
                                radius: 6
                                color: on ? PTheme.surfaceRaised : "transparent"
                                border.color: on ? PTheme.border : "transparent"
                                PIcon {
                                    anchors.centerIn: parent
                                    name: modelData.i
                                    size: 15
                                    color: parent.on ? PTheme.accent : PTheme.textTertiary
                                }
                                activeFocusOnTab: true
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: modelData.t
                                Accessible.checked: on
                                Accessible.onPressAction: Prefs.view = modelData.k
                                // macOS sends a radio button's press as "toggle".
                                Accessible.onToggleAction: Prefs.view = modelData.k
                                Keys.onReturnPressed: Prefs.view = modelData.k
                                Keys.onSpacePressed: Prefs.view = modelData.k
                                FocusRing { shown: parent.activeFocus; gap: 0; cornerRadius: 6 }
                                MouseArea {
                                    id: viewMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: Prefs.view = modelData.k
                                }
                                ToolTip.visible: viewMouse.containsMouse
                                ToolTip.delay: 500
                                ToolTip.text: modelData.t
                            }
                        }
                    }
                }
            }
        }

        // Command bar
        Rectangle {
            id: bar
            width: parent.width
            height: 50
            radius: PTheme.radiusLarge
            color: PTheme.surfaceRaised
            border.color: command.activeFocus ? PTheme.accent : PTheme.border
            border.width: command.activeFocus ? 1.5 : 1

            // Soft glow while focused
            Rectangle {
                z: -1
                anchors.fill: parent
                anchors.margins: -4
                radius: parent.radius + 4
                color: "transparent"
                border.width: 4
                border.color: PTheme.accentGlow
                visible: command.activeFocus
            }

            PIcon {
                id: barIcon
                name: page.looksLikeAddress ? "bolt" : "search"
                size: 18
                color: command.activeFocus ? PTheme.accent : PTheme.textTertiary
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
            }
            TextField {
                id: command
                anchors.left: barIcon.right
                anchors.right: hint.left
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                background: null
                font.pixelSize: PTheme.fontLarge
                color: PTheme.text
                selectionColor: Qt.alpha(PTheme.accent, 0.35)
                selectedTextColor: PTheme.text
                placeholderTextColor: PTheme.textTertiary
                placeholderText: qsTr("Search, or type an address to connect")
                Accessible.name: qsTr("Search connections, type an address to connect, or a command")
                onAccepted: page.commit()
                Keys.onEscapePressed: { text = ""; focus = false }
                // Down: into the connections, to move with the arrow keys.
                Keys.onDownPressed: page.focusConnections()
            }
            Binding { // keep the list filtered by what's typed
                target: ConnectionList
                property: "search"
                value: command.text.trim()
            }
            Rectangle {
                id: hint
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                width: hintText.implicitWidth + 12
                height: 22
                radius: 5
                color: PTheme.surface
                border.color: PTheme.border
                Text {
                    font.family: PTheme.fontFamily
                    id: hintText
                    anchors.centerIn: parent
                    text: page.query.length > 0 ? qsTr("↵ to connect") : (Qt.platform.os === "osx" ? "⌘K" : "Ctrl+K")
                    font.pixelSize: PTheme.fontSmall
                    color: PTheme.textTertiary
                }
            }
        }

        // While the bar is focused and empty: what you can type.
        Text {
            font.family: PTheme.fontFamily
            visible: command.activeFocus && page.query.length === 0
            width: parent.width
            leftPadding: 4
            elide: Text.ElideRight
            text: qsTr("Try  workstation.local  ·  nas:5901  ·  rdp desktop  ·  ssh me@server  ·  or a command, such as “settings”")
            font.pixelSize: PTheme.fontSmall + 1
            color: PTheme.textTertiary
        }

        // What Enter will do, and protocol filters
        Item {
            width: parent.width
            height: 30

            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                visible: page.query.length === 0
                Repeater {
                    model: [
                        { k: "", t: qsTr("All"), n: Store.protoCounts.all },
                        { k: "vnc", t: "VNC", n: Store.protoCounts.vnc },
                        { k: "rdp", t: "RDP", n: Store.protoCounts.rdp },
                        { k: "ssh", t: "SSH", n: Store.protoCounts.ssh },
                    ].concat(Store.protoCounts.spice > 0 ? [{ k: "spice", t: "SPICE", n: Store.protoCounts.spice }] : [])
                     .concat(Store.protoCounts.serial > 0 ? [{ k: "serial", t: qsTr("Serial"), n: Store.protoCounts.serial }] : [])
                    Chip {
                        required property var modelData
                        text: modelData.t
                        count: modelData.n
                        dotColor: modelData.k ? PTheme.protoColor(modelData.k) : "transparent"
                        on: ConnectionList.proto === modelData.k
                        onClicked: ConnectionList.proto = modelData.k
                    }
                }
                // Combines with the protocol chips; remembered between launches.
                Rectangle {
                    width: 1; height: 16
                    anchors.verticalCenter: parent.verticalCenter
                    color: PTheme.border
                }
                Chip {
                    text: qsTr("Online")
                    count: Store.onlineCount
                    dotColor: PTheme.success
                    on: Prefs.onlineOnly
                    onClicked: Prefs.onlineOnly = !Prefs.onlineOnly
                    ToolTip.visible: hovered
                    ToolTip.delay: 600
                    ToolTip.text: Prefs.onlineOnly ? qsTr("Showing only computers that answer right now. Click to show all.")
                                                   : qsTr("Show only computers that answer right now")
                }
            }

            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                visible: page.query.length > 0
                Text {
                    font.family: PTheme.fontFamily
                    text: qsTr("Enter:")
                    font.pixelSize: PTheme.fontBody
                    color: PTheme.textTertiary
                    anchors.verticalCenter: parent.verticalCenter
                }
                Chip {
                    visible: ConnectionList.count > 0
                    on: true
                    iconName: "play"
                    text: ConnectionList.count > 0 ? qsTr("Open “%1”").arg(Store.get(ConnectionList.idAt(0)).name || "") : ""
                    onClicked: page.commit()
                }
                Repeater {
                    model: page.matchedCommands
                    Chip {
                        required property var modelData
                        required property int index
                        on: ConnectionList.count === 0 && index === 0
                        iconName: "chevron"
                        text: modelData.t
                        onClicked: page.runCommand(modelData.k)
                    }
                }
                Chip {
                    visible: page.parsed.host !== undefined && (page.looksLikeAddress || (ConnectionList.count === 0 && page.matchedCommands.length === 0))
                    on: ConnectionList.count === 0 && page.matchedCommands.length === 0
                    iconName: "bolt"
                    text: page.parsed.host !== undefined
                          ? qsTr("Connect to %1 with %2").arg(page.parsed.host + (page.parsed.port ? ":" + page.parsed.port : "")).arg((page.parsed.proto || "").toUpperCase())
                          : ""
                    onClicked: page.connectTyped()
                }
            }
        }
    }

    // ---- Cards ----
    GridView {
        id: grid
        visible: page.cards && count > 0
        anchors.top: top.bottom
        anchors.topMargin: 12
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        clip: true
        model: ConnectionList
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        activeFocusOnTab: true
        keyNavigationEnabled: true
        Keys.onPressed: (e) => page.viewKeys(grid, e)
        Accessible.role: Accessible.List
        Accessible.name: page.title
        readonly property int columns: Math.max(1, Math.floor(width / 250))
        cellWidth: Math.floor(width / columns)
        cellHeight: Math.round((cellWidth - 16) * 0.58) + 92
        delegate: ConnectionCard {
            width: grid.cellWidth
            height: grid.cellHeight
            topMatch: page.query.length > 0 && index === 0
            focused: GridView.isCurrentItem && grid.activeFocus
            onActivated: page.connect(connectionId)
            onMenuRequested: (item, x, y) => page.showMenu(connectionId, favorite, item, x, y)
        }
        footer: Item { width: 1; height: 16 }
    }

    // ---- List ----
    ListView {
        id: list
        visible: !page.cards && count > 0
        anchors.top: top.bottom
        anchors.topMargin: 12
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        clip: true
        spacing: 2
        model: ConnectionList
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        activeFocusOnTab: true
        keyNavigationEnabled: true
        Keys.onPressed: (e) => page.viewKeys(list, e)
        Accessible.role: Accessible.List
        Accessible.name: page.title
        delegate: ConnectionRow {
            width: list.width
            topMatch: page.query.length > 0 && index === 0
            focused: ListView.isCurrentItem && list.activeFocus
            onActivated: page.connect(connectionId)
            onEditRequested: page.editConnection(connectionId)
            onMenuRequested: (item, x, y) => page.showMenu(connectionId, favorite, item, x, y)
        }
    }

    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        onEntered: (drag) => drag.accept(Qt.CopyAction)
        onDropped: (drop) => { for (const u of drop.urls) page.openFile(u) }
    }

    // ---- Empty states ----
    Column {
        visible: ConnectionList.count === 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: top.bottom
        anchors.topMargin: Math.max(30, (page.height - top.height) / 2 - 170)
        // Wide enough for the five starting points side by side: anything
        // outside it can be seen but not clicked.
        width: Math.min(5 * 190 + 4 * 12, parent.width - 60)
        spacing: 12

        // First run: nothing saved yet
        Column {
            visible: Store.count === 0 && page.query.length === 0
            width: parent.width
            spacing: 12
            Text {
                font.family: PTheme.fontFamily
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("What would you like to connect to?")
                font.pixelSize: PTheme.fontTitle + 2
                font.weight: Font.Bold
                color: PTheme.text
            }
            Text {
                font.family: PTheme.fontFamily
                width: Math.min(parent.width, 600)
                anchors.horizontalCenter: parent.horizontalCenter
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: qsTr("Type an address in the bar above to connect right away, or pick a starting point to save a connection with the right settings.")
                font.pixelSize: PTheme.fontBody + 1
                color: PTheme.textSecondary
            }
            Item { width: 1; height: 8 }
            // Wraps onto a second line when the window is too narrow for all five.
            Grid {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 12
                // As many as fit, spread evenly over the lines (3 + 2 rather than 4 + 1).
                readonly property int fit: Math.max(1, Math.min(5, Math.floor((parent.width + spacing) / (190 + spacing))))
                columns: Math.ceil(5 / Math.ceil(5 / fit))
                Preset { proto: "vnc"; title: qsTr("Any VNC server"); detail: qsTr("VNC · screen sharing"); prefill: ({}) }
                Preset { proto: "rdp"; title: qsTr("Windows or GNOME"); detail: qsTr("RDP · your own desktop"); prefill: ({ os: "windows" }) }
                Preset { proto: "ssh"; title: qsTr("Server"); detail: qsTr("SSH · terminal"); prefill: ({ os: "linux" }) }
                Preset { proto: "spice"; title: qsTr("Virtual machine"); detail: qsTr("SPICE · Proxmox, libvirt"); prefill: ({ os: "linux" }) }
                Preset { proto: "serial"; title: qsTr("Console cable"); detail: qsTr("Serial · routers, Raspberry Pi"); prefill: ({}) }
            }
        }

        // Nothing in this section / filter
        Column {
            visible: !(Store.count === 0 && page.query.length === 0)
            width: parent.width
            spacing: 10
            PIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: page.query.length > 0 ? "search" : page.offlineHidden ? "pulse"
                    : (page.section === "favorites" ? "star" : "grid")
                size: 34
                color: PTheme.textTertiary
            }
            Text {
                font.family: PTheme.fontFamily
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: page.query.length > 0
                    ? (ConnectionList.hiddenOffline > 0 ? qsTr("No online connection matches “%1”")
                                                        : qsTr("No saved connection matches “%1”")).arg(page.query)
                    : page.offlineHidden ? qsTr("Nothing online right now")
                    : page.section === "favorites" ? qsTr("No favorites yet")
                    : page.section === "recent" ? qsTr("Nothing used yet")
                    : ConnectionList.proto ? qsTr("No %1 connections here").arg(ConnectionList.proto.toUpperCase())
                    : qsTr("This group is empty")
                font.pixelSize: PTheme.fontLarge + 1
                font.weight: Font.DemiBold
                color: PTheme.text
            }
            Text {
                font.family: PTheme.fontFamily
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: page.query.length > 0
                      ? (page.parsed.host !== undefined ? qsTr("Press Enter to connect to it as an address.")
                         : ConnectionList.hiddenOffline > 0 ? qsTr("Matches that are offline are hidden.") : "")
                      : page.offlineHidden ? qsTr("The computers here aren't answering, or haven't been checked yet.")
                      : page.section === "favorites" ? qsTr("Click the star on a connection to keep it here.")
                      : page.section === "recent" ? qsTr("Connections you open show up here, most recent first.")
                      : ""
                font.pixelSize: PTheme.fontBody + 1
                color: PTheme.textSecondary
            }
            PButton {
                visible: Prefs.onlineOnly && ConnectionList.hiddenOffline > 0
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Show Offline Computers Too")
                onClicked: Prefs.onlineOnly = false
            }
        }
    }

    // ---- Pieces ----

    component IconButton: Rectangle {
        id: ib
        property string iconName
        property string tip
        signal clicked()
        width: 30; height: 30
        radius: PTheme.radius
        color: ibMouse.containsMouse ? PTheme.rowHover : "transparent"
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: tip
        Accessible.onPressAction: ib.clicked()
        Keys.onReturnPressed: ib.clicked()
        Keys.onSpacePressed: ib.clicked()
        FocusRing { shown: ib.activeFocus; gap: 0 }
        opacity: enabled ? 1 : 0.4
        PIcon { anchors.centerIn: parent; name: ib.iconName; size: 17; color: PTheme.textSecondary }
        MouseArea { id: ibMouse; anchors.fill: parent; hoverEnabled: true; onClicked: ib.clicked() }
        ToolTip.visible: ibMouse.containsMouse
        ToolTip.delay: 500
        ToolTip.text: tip
    }

    component Chip: Rectangle {
        id: chip
        property string text
        property int count: -1
        property bool on: false
        property string iconName: ""
        property color dotColor: "transparent"
        readonly property alias hovered: chipMouse.containsMouse
        signal clicked()
        width: chipRow.implicitWidth + 22
        height: 28
        radius: 14
        color: on ? PTheme.accentSoft : (chipMouse.containsMouse ? PTheme.rowHover : "transparent")
        border.color: on ? Qt.alpha(PTheme.accent, 0.6) : PTheme.border
        Row {
            id: chipRow
            anchors.centerIn: parent
            spacing: 6
            Rectangle {
                visible: chip.dotColor.a > 0
                width: 7; height: 7; radius: 3.5
                color: chip.dotColor
                anchors.verticalCenter: parent.verticalCenter
            }
            PIcon {
                visible: chip.iconName !== ""
                name: chip.iconName
                size: 14
                color: chip.on ? PTheme.accentText : PTheme.textSecondary
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                font.family: PTheme.fontFamily
                text: chip.text
                font.pixelSize: PTheme.fontBody
                font.weight: chip.on ? Font.DemiBold : Font.Normal
                color: chip.on ? PTheme.accentText : PTheme.text
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                visible: chip.count >= 0
                text: chip.count
                font.pixelSize: PTheme.fontSmall
                font.family: PTheme.monoFamily
                color: chip.on ? PTheme.accentText : PTheme.textTertiary
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: chip.text + (chip.count >= 0 ? ", " + chip.count : "")
        Accessible.checkable: true
        Accessible.checked: chip.on
        Accessible.onPressAction: chip.clicked()
        Keys.onReturnPressed: chip.clicked()
        Keys.onSpacePressed: chip.clicked()
        FocusRing { shown: chip.activeFocus; gap: 1; cornerRadius: chip.radius }
        MouseArea { id: chipMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: chip.clicked() }
    }

    component Preset: Rectangle {
        id: preset
        property string proto
        property string title
        property string detail
        property var prefill
        width: 190; height: 118
        radius: PTheme.radiusLarge
        color: presetMouse.containsMouse ? PTheme.surfaceRaised : PTheme.card
        border.color: presetMouse.containsMouse ? PTheme.accent : PTheme.border
        Column {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 6
            Rectangle {
                width: 36; height: 36; radius: 9
                color: Qt.alpha(PTheme.protoColor(preset.proto), 0.14)
                PIcon { anchors.centerIn: parent; name: PTheme.protoIcon(preset.proto); size: 20; color: PTheme.protoColor(preset.proto) }
            }
            Item { width: 1; height: 4 }
            Text { font.family: PTheme.fontFamily; text: preset.title; font.pixelSize: PTheme.fontBody + 1; font.weight: Font.DemiBold; color: PTheme.text }
            Text { font.family: PTheme.fontFamily; text: preset.detail; font.pixelSize: PTheme.fontSmall + 1; color: PTheme.textSecondary }
        }
        MouseArea {
            id: presetMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: page.newConnection(preset.proto, preset.prefill)
        }
    }

    Menu {
        id: connectionMenu
        property string connectionId
        property bool favorite
        property string group
        delegate: PMenuItem {} // gives "Move to Group" its icon
        PMenuItem { iconName: "play"; text: qsTr("Connect"); onTriggered: page.connect(connectionMenu.connectionId) }
        PMenuItem { iconName: "pencil"; text: qsTr("Edit…"); onTriggered: page.editConnection(connectionMenu.connectionId) }
        PMenuItem { iconName: "file"; text: qsTr("Duplicate"); onTriggered: Store.duplicate(connectionMenu.connectionId) }
        // The same as dragging it onto a group in the sidebar.
        Menu {
            id: moveMenu
            property string iconName: "folder"
            title: qsTr("Move to Group")
            Instantiator {
                model: Store.groups
                delegate: MenuItem {
                    required property var modelData
                    readonly property string groupName: modelData.name
                    text: modelData.name
                    // The group it's in now is ticked (see showMenu); choosing it again does nothing.
                    checkable: true
                    onTriggered: page.moveLater(connectionMenu.connectionId, groupName)
                }
                onObjectAdded: (index, object) => moveMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => moveMenu.removeItem(object)
            }
            MenuSeparator {}
            MenuItem {
                readonly property string groupName: ""
                text: qsTr("No group")
                checkable: true
                onTriggered: page.moveLater(connectionMenu.connectionId, "")
            }
            MenuItem {
                readonly property string groupName: "\u0000new" // never a group's name
                text: qsTr("New Group…")
                checkable: true // lines its text up with the others; never ticked
                onTriggered: page.moveLater(connectionMenu.connectionId, null)
            }
        }
        PMenuItem {
            iconName: connectionMenu.favorite ? "star-fill" : "star"
            text: connectionMenu.favorite ? qsTr("Remove from favorites") : qsTr("Add to favorites")
            onTriggered: Store.toggleFavorite(connectionMenu.connectionId)
        }
        PMenuItem { iconName: "export"; text: qsTr("Export…"); onTriggered: page.exportConnections([connectionMenu.connectionId]) }
        PMenuItem {
            iconName: "export"
            text: qsTr("Export .rdp…")
            enabled: Store.get(connectionMenu.connectionId).proto === "rdp"
            onTriggered: { exportDialog.connectionId = connectionMenu.connectionId; exportDialog.open() }
        }
        MenuSeparator {}
        PMenuItem {
            iconName: "trash"
            text: qsTr("Delete…")
            onTriggered: { deleteConfirm.connectionId = connectionMenu.connectionId; deleteConfirm.open() }
        }
    }

    FileDialog {
        id: importDialog
        title: qsTr("Import or open a file")
        nameFilters: [qsTr("Connections, Remote Desktop and console files (*.phr *.rdp *.vv)"),
                      qsTr("Phosphor connections (*.phr)"), qsTr("Remote Desktop files (*.rdp)"),
                      qsTr("Virtual machine consoles (*.vv)")]
        onAccepted: page.openFile(selectedFile)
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

    PDialog {
        id: fileError
        showCancel: false
    }

    PDialog {
        id: deleteConfirm
        property string connectionId
        text: qsTr("Delete “%1”?").arg(Store.get(connectionId).name || "")
        informativeText: qsTr("The connection, its saved password and its screen preview are removed from this computer.")
        confirmText: qsTr("Delete")
        destructive: true
        onAccepted: {
            Credentials.removePassword(connectionId)
            Store.remove(connectionId)
        }
    }
}
