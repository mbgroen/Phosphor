import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window

ApplicationWindow {
    id: window
    width: 1240
    height: 780
    minimumWidth: 900
    minimumHeight: 560
    visible: true
    title: "Phosphor"
    color: PTheme.window

    // Feed our theme into the standard controls (combo boxes, check boxes,
    // menus, spin boxes) so they match on every platform and in dark mode.
    palette {
        window: PTheme.window
        windowText: PTheme.text
        base: PTheme.surfaceRaised
        alternateBase: PTheme.rowAlt
        text: PTheme.text
        button: PTheme.surfaceRaised
        buttonText: PTheme.text
        brightText: PTheme.onAccent
        highlight: PTheme.accent
        highlightedText: PTheme.onAccent
        placeholderText: PTheme.textTertiary
        light: PTheme.surfaceRaised
        midlight: PTheme.rowHover
        mid: PTheme.borderStrong
        dark: PTheme.borderStrong
        shadow: PTheme.dark ? "#000000" : "#B0B0B5"
        toolTipBase: PTheme.surfaceRaised
        toolTipText: PTheme.text
        link: PTheme.accent
    }

    // "all" | "favorites" | "history" | "group:<name>" | "session:<id>"
    property string selection: "all"
    readonly property bool showingSession: selection.startsWith("session:")
    readonly property bool showingHistory: selection === "history"

    function select(key) {
        selection = key
        if (!showingSession && !showingHistory)
            ConnectionList.section = key
    }

    function showSession(sessionId) {
        select("session:" + sessionId)
    }

    Connections {
        target: Sessions
        function onOpenSessionsChanged() {
            // If the session we were looking at went away, go back to the list.
            if (window.showingSession && !Sessions.session(window.selection.substring(8)))
                window.select(ConnectionList.section)
        }
    }

    Sidebar {
        id: sidebar
        width: PTheme.sidebarWidth
        height: parent.height
        visible: !(window.visibility === Window.FullScreen && window.showingSession)
        selection: window.selection
        onSelected: (key) => window.select(key)
        onSettingsRequested: aboutPopup.open()
    }

    Item {
        id: content
        anchors.left: sidebar.visible ? sidebar.right : parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom

        // Connections
        Item {
            anchors.fill: parent
            visible: !window.showingSession && !window.showingHistory

            PageHeader {
                id: listHeader
                width: parent.width
                title: connectionsPage.sectionTitle
                subtitle: ConnectionList.count + (ConnectionList.count === 1 ? qsTr(" connection") : qsTr(" connections"))
                PTextField {
                    id: search
                    width: 300
                    placeholderText: qsTr("Search by name, server or user")
                    leftPadding: 30
                    onTextChanged: ConnectionList.search = text
                    PIcon {
                        name: "search"
                        size: 15
                        color: PTheme.textTertiary
                        x: 10
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }

            ConnectionsPage {
                id: connectionsPage
                anchors.top: listHeader.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                section: window.selection
                sectionTitle: window.selection === "favorites" ? qsTr("Favorites")
                            : window.selection.startsWith("group:") ? window.selection.substring(6)
                            : qsTr("All connections")
                sectionIcon: window.selection === "favorites" ? "star"
                           : window.selection.startsWith("group:") ? "folder" : "servers"
                onOpenSession: (sid) => window.showSession(sid)
                onEditConnection: (id) => editor.edit(id)
                onNewConnection: (proto) => editor.create(proto,
                    window.selection.startsWith("group:") ? { group: window.selection.substring(6) } : null)
            }
        }

        // History
        Item {
            anchors.fill: parent
            visible: window.showingHistory
            PageHeader {
                id: historyHeader
                width: parent.width
                title: qsTr("History")
                subtitle: History.count + (History.count === 1 ? qsTr(" session") : qsTr(" sessions"))
            }
            HistoryPage {
                anchors.top: historyHeader.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
            }
        }

        // Sessions: one page per open session, kept alive while you switch
        Repeater {
            model: Sessions
            SessionPage {
                required property string sessionId
                anchors.fill: parent
                visible: window.selection === "session:" + sessionId
                session: Sessions.session(sessionId)
                onClosed: Sessions.close(sessionId)
                onToggleFullScreen: window.visibility === Window.FullScreen ? window.showNormal() : window.showFullScreen()
            }
        }
    }

    ConnectionEditor {
        id: editor
        onSaved: (id, connectNow) => {
            if (connectNow) {
                const sid = Sessions.open(id)
                if (sid) window.showSession(sid)
            }
        }
    }

    Popup {
        id: aboutPopup
        modal: true
        anchors.centerIn: Overlay.overlay
        width: 380
        padding: 24
        background: Rectangle { radius: 12; color: PTheme.window; border.color: PTheme.border }
        contentItem: Column {
            spacing: 10
            Text {
                text: qsTr("Appearance")
                font.pixelSize: PTheme.fontBody
                font.weight: Font.DemiBold
                color: PTheme.text
            }
            Row {
                id: appearanceChoice
                width: parent.width
                Repeater {
                    model: [{ k: "system", t: qsTr("System") }, { k: "light", t: qsTr("Light") }, { k: "dark", t: qsTr("Dark") }]
                    Rectangle {
                        required property var modelData
                        required property int index
                        readonly property bool on: Appearance.mode === modelData.k
                        width: appearanceChoice.width / 3
                        height: 30
                        radius: 6
                        color: on ? PTheme.accent : PTheme.surfaceRaised
                        border.color: on ? PTheme.accent : PTheme.border
                        Text {
                            anchors.centerIn: parent
                            text: modelData.t
                            font.pixelSize: PTheme.fontBody
                            font.weight: parent.on ? Font.DemiBold : Font.Normal
                            color: parent.on ? PTheme.onAccent : PTheme.text
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: Appearance.mode = modelData.k
                        }
                    }
                }
            }
            Rectangle { width: parent.width; height: 1; color: PTheme.border }
            Item { width: 1; height: 4 }
            Image {
                source: Qt.resolvedUrl("icons/app.svg")
                sourceSize: Qt.size(64, 64)
                anchors.horizontalCenter: parent.horizontalCenter
            }
            Text {
                text: "Phosphor " + AppVersion
                font.pixelSize: PTheme.fontTitle
                font.weight: Font.Bold
                color: PTheme.text
                anchors.horizontalCenter: parent.horizontalCenter
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: qsTr("Free and open-source remote desktop client for VNC, RDP and SSH.\nLicensed under the GNU GPL v3.\n\nBuilt with Qt, libvncclient, FreeRDP and libssh.")
                font.pixelSize: PTheme.fontBody
                color: PTheme.textSecondary
            }
        }
    }

    Shortcut {
        sequences: [StandardKey.New]
        onActivated: editor.create("vnc")
    }
    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: { window.select(ConnectionList.section); search.forceActiveFocus() }
    }
}
