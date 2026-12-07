import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import QtQuick.Dialogs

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

    // Full screen that a session's button turned on. It stays while you
    // move between sessions and pages, until you press the button again or
    // the session you're looking at ends (Disconnect, Close); then the
    // window goes back the way it was before.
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
        // A console file (.vv) opened from Finder, Explorer or the command line.
        function onExternalSessionOpened(sessionId, error) {
            window.raise()
            window.requestActivate()
            if (sessionId) window.showSession(sessionId)
            else { openError.text = error; openError.open() }
        }
        function onOpenSessionsChanged() {
            // If the session we were looking at went away, go back home.
            if (window.showingSession && !Sessions.session(window.selection.substring(8))) {
                if (window.fullScreenForSession) window.leaveSessionFullScreen()
                window.goHome()
            }
        }
    }

    // In full screen the session gets the whole screen. The sidebar button
    // slides the sidebar in over it; picking something (another live
    // session, say), clicking beside it or pressing Esc slides it away again.
    readonly property bool sidebarOverlay: showingSession && visibility === Window.FullScreen
    property bool sidebarPeek: false
    onSidebarOverlayChanged: sidebarPeek = false
    function toggleSidebar() {
        if (sidebarOverlay) sidebarPeek = !sidebarPeek
        else sidebarHiddenInSession = !sidebarHiddenInSession
    }

    // Click beside the slid-in sidebar to close it.
    MouseArea {
        anchors.fill: parent
        z: 1
        visible: window.sidebarOverlay && window.sidebarPeek
        onClicked: window.sidebarPeek = false
        Rectangle { anchors.fill: parent; color: "#000000"; opacity: 0.25 }
    }

    Sidebar {
        id: sidebar
        width: PTheme.sidebarWidth
        height: parent.height
        z: window.sidebarOverlay ? 2 : 0
        x: window.sidebarOverlay && !window.sidebarPeek ? -width : 0
        Behavior on x {
            enabled: window.sidebarOverlay
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }
        visible: window.sidebarOverlay ? x > -width : !(window.showingSession && window.sidebarHiddenInSession)
        selection: window.selection
        onSelected: (key) => { window.sidebarPeek = false; window.select(key) }
        onNewRequested: { window.sidebarPeek = false; editor.create("vnc", window.selection.startsWith("group:") ? { group: window.selection.substring(6) } : null) }
        onSettingsRequested: { window.sidebarPeek = false; settings.open() }

        // A shadow along its edge while it lies over the session
        Rectangle {
            visible: window.sidebarOverlay
            x: parent.width
            width: 14
            height: parent.height
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#40000000" }
                GradientStop { position: 1; color: "#00000000" }
            }
        }
    }
    Shortcut {
        sequence: "Escape"
        enabled: window.sidebarOverlay && window.sidebarPeek
        onActivated: window.sidebarPeek = false
    }

    Item {
        id: content
        anchors.left: sidebar.visible && !window.sidebarOverlay ? sidebar.right : parent.left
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
            onShowHistory: window.select("history")
            onExportConnections: (ids) => exportSheet.start(ids)
            onImportConnections: (file) => importSheet.openFile(file)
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
                sidebarShown: window.sidebarOverlay ? window.sidebarPeek : sidebar.visible
                fullScreen: window.visibility === Window.FullScreen
                onClosed: Sessions.close(sessionId)
                onToggleSidebar: window.toggleSidebar()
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

    SettingsPanel {
        id: settings
        onExportRequested: { settings.close(); exportSheet.start([]) }
        onImportRequested: { settings.close(); importDialog.open() }
    }

    // ---- Moving connections between computers (.phr files) ----
    ExportSheet {
        id: exportSheet
        onFinished: (message) => toast.show(message)
        onFailed: (message) => { openError.text = message; openError.open() }
    }
    ImportSheet {
        id: importSheet
        onFinished: (message) => { window.goHome(); toast.show(message) }
        onFailed: (message) => { openError.text = message; openError.open() }
    }
    FileDialog {
        id: importDialog
        title: qsTr("Import connections")
        nameFilters: [qsTr("Phosphor connections (*.phr)")]
        onAccepted: importSheet.openFile(selectedFile)
    }
    Connections {
        target: Transfer
        // A .phr file opened from Finder, Explorer or the command line.
        function onFileOpened(file) {
            window.raise()
            window.requestActivate()
            importSheet.openFile(file)
        }
    }

    // A short confirmation at the bottom of the window.
    Rectangle {
        id: toast
        property string message
        function show(text) { message = text; opacity = 1; toastTimer.restart() }
        z: 10
        opacity: 0
        visible: opacity > 0
        anchors.horizontalCenter: content.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 28
        width: Math.min(toastText.implicitWidth + 32, content.width - 40)
        height: 38
        radius: 19
        color: PTheme.dark ? "#2A3336" : "#1F2628"
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Text {
            id: toastText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - 32)
            elide: Text.ElideMiddle
            text: toast.message
            font.pixelSize: PTheme.fontBody
            color: "#FFFFFF"
        }
        Timer { id: toastTimer; interval: 3500; onTriggered: toast.opacity = 0 }
    }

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
        // The session log: ⌘Y on a Mac (like Safari's history), Ctrl+H elsewhere.
        sequence: Qt.platform.os === "osx" ? "Meta+Y" : "Ctrl+H"
        onActivated: window.select("history")
    }
    Shortcut {
        sequences: [StandardKey.Preferences, Qt.platform.os === "osx" ? "Meta+," : "Ctrl+,"]
        onActivated: settings.open()
    }

    MessageDialog {
        id: openError
        buttons: MessageDialog.Ok
    }
}
