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

    // "all" | "favorites" | "recent" | "nearby" | "history" | "group:<name>" | "session:<id>"
    property string selection: "all"
    property bool sidebarHiddenInSession: false
    readonly property bool showingSession: selection.startsWith("session:")
    readonly property bool showingHistory: selection === "history"
    readonly property bool showingNearby: selection === "nearby"
    // Look around the network while the Nearby page is open, and once at
    // start so its count in the sidebar is there when you look.
    Binding { target: Nearby; property: "active"; value: window.showingNearby }
    Component.onCompleted: Nearby.refresh()

    // Full screen that a session's button turned on. It ends with the
    // session: leaving the session page (Disconnect, Close, going back to
    // the connections) puts the window back the way it was before.
    property bool fullScreenForSession: false
    property int visibilityBeforeFullScreen: Window.Windowed
    function toggleSessionFullScreen() {
        if (visibility === Window.FullScreen) {
            leaveSessionFullScreen()
        } else {
            visibilityBeforeFullScreen = visibility
            fullScreenForSession = true
            showFullScreen()
        }
    }
    function leaveSessionFullScreen() {
        if (visibility === Window.FullScreen)
            visibilityBeforeFullScreen === Window.Maximized ? showMaximized() : showNormal()
        fullScreenForSession = false
    }
    onVisibilityChanged: if (visibility !== Window.FullScreen) fullScreenForSession = false
    onShowingSessionChanged: if (!showingSession && fullScreenForSession) leaveSessionFullScreen()

    function select(key) {
        selection = key
        if (!showingSession && !showingHistory && !showingNearby)
            ConnectionList.section = key
    }

    function showSession(sessionId) {
        select("session:" + sessionId)
    }

    function goHome() {
        select(ConnectionList.section)
    }

    Connections {
        target: Sessions
        function onOpenSessionsChanged() {
            // If the session we were looking at went away, go back home.
            if (window.showingSession && !Sessions.session(window.selection.substring(8)))
                window.goHome()
        }
    }

    Sidebar {
        id: sidebar
        width: PTheme.sidebarWidth
        height: parent.height
        visible: !(window.showingSession && (window.sidebarHiddenInSession || window.visibility === Window.FullScreen))
        selection: window.selection
        onSelected: (key) => window.select(key)
        onNewRequested: editor.create("vnc", window.selection.startsWith("group:") ? { group: window.selection.substring(6) } : null)
        onSettingsRequested: settings.open()
    }

    Item {
        id: content
        anchors.left: sidebar.visible ? sidebar.right : parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom

        HomePage {
            id: home
            anchors.fill: parent
            visible: !window.showingSession && !window.showingHistory && !window.showingNearby
            section: window.selection
            onOpenSession: (sid) => window.showSession(sid)
            onEditConnection: (id) => editor.edit(id)
            onNewConnection: (proto, prefill) => {
                const p = Object.assign({}, prefill || {})
                if (window.selection.startsWith("group:")) p.group = window.selection.substring(6)
                editor.create(proto, p)
            }
        }

        HistoryPage {
            anchors.fill: parent
            visible: window.showingHistory
            onOpenSession: (sid) => window.showSession(sid)
        }

        NearbyPage {
            anchors.fill: parent
            visible: window.showingNearby
            onOpenSession: (sid) => window.showSession(sid)
        }

        // Sessions: one page per open session, kept alive while you switch
        Repeater {
            model: Sessions
            SessionPage {
                required property string sessionId
                anchors.fill: parent
                visible: window.selection === "session:" + sessionId
                session: Sessions.session(sessionId)
                sidebarShown: sidebar.visible
                onClosed: Sessions.close(sessionId)
                onToggleSidebar: window.sidebarHiddenInSession = !window.sidebarHiddenInSession
                onToggleFullScreen: window.toggleSessionFullScreen()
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

    SettingsPanel { id: settings }

    Shortcut {
        sequences: [StandardKey.New]
        onActivated: editor.create("vnc")
    }
    Shortcut {
        // With AA_MacDontSwapCtrlAndMeta, "Meta" is the Command key on macOS.
        sequences: [StandardKey.Find, Qt.platform.os === "osx" ? "Meta+K" : "Ctrl+K"]
        onActivated: { window.goHome(); home.focusSearch() }
    }
    Shortcut {
        sequences: [StandardKey.Preferences, Qt.platform.os === "osx" ? "Meta+," : "Ctrl+,"]
        onActivated: settings.open()
    }
}
