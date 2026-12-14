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

    // Side by side: two live sessions next to each other, [left, right].
    // It shows while you look at either of them; picking a third session
    // shows that one alone, and coming back to one of the two shows both.
    property var splitIds: []
    property real splitRatio: 0.5
    readonly property string currentSessionId: showingSession ? selection.substring(8) : ""
    readonly property bool splitShown: splitIds.length === 2 && splitIds.indexOf(currentSessionId) >= 0
    function showBeside(sessionId, otherId) {
        splitIds = [sessionId, otherId]
        splitRatio = 0.5
        showSession(sessionId)
    }
    function showAlone(sessionId) {
        splitIds = []
        showSession(sessionId)
    }
    // Clicking into one of the two makes it the one you're working in.
    onActiveFocusItemChanged: {
        if (!splitShown) return
        for (let it = activeFocusItem; it; it = it.parent) {
            if (it.objectName === "sessionPage") {
                const sid = it.session ? it.session.sessionId : ""
                if (sid && sid !== currentSessionId && splitIds.indexOf(sid) >= 0) showSession(sid)
                return
            }
        }
    }

    function goHome() {
        select(ConnectionList.section)
    }

    // After moving a connection to another group: say where, with Undo.
    function offerUndoMove(connectionId, from, to) {
        const name = Store.get(connectionId).name || ""
        toast.show(to ? qsTr("Moved “%1” to %2").arg(name).arg(to) : qsTr("Took “%1” out of its group").arg(name),
                   qsTr("Undo"), () => Store.moveToGroup(connectionId, from))
    }

    // The session page you're looking at, for the app menu's Session part.
    function currentPage() {
        if (!showingSession) return null
        for (let i = 0; i < sessionPages.count; ++i) {
            const p = sessionPages.itemAt(i)
            if (p && p.session && p.session.sessionId === currentSessionId) return p
        }
        return null
    }

    // Commands, from the app menu and from the command bar on the home screen.
    function runCommand(key) {
        switch (key) {
        case "new": editor.create("vnc", selection.startsWith("group:") ? { group: selection.substring(6) } : null); break
        case "import": importDialog.open(); break
        case "export": exportSheet.start([]); break
        case "find": goHome(); home.focusSearch(); break
        case "log": select("history"); break
        case "nearby": select("nearby"); break
        case "favorites": select("favorites"); break
        case "recent": select("recent"); break
        case "all": select("all"); break
        case "cards": Prefs.view = "cards"; break
        case "list": Prefs.view = "list"; break
        case "settings": settings.open(); break
        case "shortcuts": shortcutsSheet.open(); break
        case "quit": Qt.quit(); break
        }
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
            // Side by side ends when one of the two goes away; show the other.
            if (window.splitIds.length === 2) {
                const left = window.splitIds.filter(id => Sessions.session(id))
                if (left.length < 2) {
                    const wasShown = window.splitShown
                    window.splitIds = []
                    if (wasShown && left.length === 1 && !Sessions.session(window.currentSessionId)) {
                        window.showSession(left[0])
                        return
                    }
                }
            }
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
        besideSessionId: window.splitShown ? window.splitIds.filter(id => id !== window.currentSessionId)[0] : ""
        onSelected: (key) => { window.sidebarPeek = false; window.select(key) }
        onNewRequested: { window.sidebarPeek = false; editor.create("vnc", window.selection.startsWith("group:") ? { group: window.selection.substring(6) } : null) }
        onSettingsRequested: { window.sidebarPeek = false; settings.open() }
        onMenuRequested: (item) => appMenu.popup(item, 0, item.height + 4)
        onMovedToGroup: (id, from, to) => window.offerUndoMove(id, from, to)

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
            onCommandRequested: (key) => window.runCommand(key)
            onMovedToGroup: (id, from, to) => window.offerUndoMove(id, from, to)
            onRenameGroupRequested: (name) => { if (window.sidebarOverlay) window.sidebarPeek = true; sidebar.startRename(name) }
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
            id: sessionPages
            model: Sessions
            SessionPage {
                required property string sessionId
                // Side by side: 0 = left, 1 = right, -1 = not in it
                readonly property int splitIndex: window.splitShown ? window.splitIds.indexOf(sessionId) : -1
                x: splitIndex === 1 ? splitDivider.x + splitDivider.width : 0
                showSidebarButton: splitIndex !== 1
                showFullScreenButton: splitIndex !== 0
                width: splitIndex === 0 ? splitDivider.x
                     : splitIndex === 1 ? content.width - x : content.width
                height: content.height
                visible: splitIndex >= 0 || window.selection === "session:" + sessionId
                inSplit: splitIndex >= 0
                active: window.selection === "session:" + sessionId
                session: Sessions.session(sessionId)
                sidebarShown: window.sidebarOverlay ? window.sidebarPeek : sidebar.visible
                fullScreen: window.visibility === Window.FullScreen
                onClosed: Sessions.close(sessionId)
                onToggleSidebar: window.toggleSidebar()
                onToggleFullScreen: window.toggleSessionFullScreen()
                onShowBeside: (otherId) => window.showBeside(sessionId, otherId)
                onShowAlone: window.showAlone(sessionId)
            }
        }

        // Side by side: a thin line between the two; drag it to share the
        // space differently, double-click to share it evenly again. Each
        // side keeps at least 320 points.
        Rectangle {
            id: splitDivider
            readonly property int minPane: 320
            visible: window.splitShown
            z: 1
            width: 1
            x: Math.round(Math.max(minPane, Math.min(content.width - minPane - width, content.width * window.splitRatio)))
            height: content.height
            color: dividerMouse.containsMouse || dividerMouse.pressed ? PTheme.accent : PTheme.chromeDivider
            MouseArea {
                id: dividerMouse
                anchors.fill: parent
                anchors.leftMargin: -4
                anchors.rightMargin: -4
                hoverEnabled: true
                cursorShape: Qt.SplitHCursor
                onPositionChanged: (m) => {
                    if (!pressed) return
                    const px = mapToItem(content, m.x, 0).x
                    window.splitRatio = Math.max(0, Math.min(1, px / content.width))
                }
                onDoubleClicked: window.splitRatio = 0.5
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

    ShortcutsSheet { id: shortcutsSheet }

    // The app menu (☰ in the sidebar): every command in one place, drawn by
    // Phosphor so it's the same on macOS, Windows and Linux.
    Menu {
        id: appMenu
        readonly property var page: window.showingSession ? window.currentPage() : null
        PMenuItem { text: qsTr("New Connection…"); keys: PTheme.keys("⌘N", "Ctrl+N"); onTriggered: window.runCommand("new") }
        PMenuItem { text: qsTr("Import or Open a File…"); onTriggered: window.runCommand("import") }
        PMenuItem { text: qsTr("Export Connections…"); enabled: Store.count > 0; onTriggered: window.runCommand("export") }
        MenuSeparator {}
        PMenuItem { text: qsTr("Find"); keys: PTheme.keys("⌘K", "Ctrl+K"); onTriggered: window.runCommand("find") }
        PMenuItem { text: qsTr("Session Log"); keys: PTheme.keys("⇧⌘H", "Ctrl+Shift+H"); onTriggered: window.runCommand("log") }
        PMenuItem { text: qsTr("Nearby"); onTriggered: window.runCommand("nearby") }
        Menu {
            title: qsTr("View")
            PMenuItem { text: qsTr("Cards"); checkable: true; checked: Prefs.view === "cards"; onTriggered: window.runCommand("cards") }
            PMenuItem { text: qsTr("List"); checkable: true; checked: Prefs.view === "list"; onTriggered: window.runCommand("list") }
        }
        Menu {
            id: sessionMenu
            title: qsTr("Session")
            enabled: appMenu.page !== null
            PMenuItem {
                text: qsTr("View Only"); checkable: true
                checked: appMenu.page !== null && appMenu.page.session !== null && appMenu.page.session.viewOnly
                enabled: appMenu.page !== null && !appMenu.page.isTerminal && appMenu.page.status === "connected"
                onTriggered: appMenu.page.toggleViewOnly()
            }
            PMenuItem {
                text: qsTr("Send Ctrl+Alt+Del")
                enabled: appMenu.page !== null && !appMenu.page.isTerminal && appMenu.page.status === "connected"
                onTriggered: appMenu.page.sendCtrlAltDel()
            }
            PMenuItem {
                text: appMenu.page !== null && appMenu.page.recording ? qsTr("Stop Recording") : qsTr("Record Session")
                enabled: appMenu.page !== null && appMenu.page.canRecord && (appMenu.page.recording || appMenu.page.status === "connected")
                onTriggered: appMenu.page.toggleRecording()
            }
            PMenuItem {
                text: appMenu.page !== null && appMenu.page.filesShown ? qsTr("Hide Files") : qsTr("Show Files")
                enabled: appMenu.page !== null && appMenu.page.hasFiles
                onTriggered: appMenu.page.toggleFiles()
            }
            PMenuItem {
                text: window.visibility === Window.FullScreen ? qsTr("Exit Full Screen") : qsTr("Full Screen")
                onTriggered: window.toggleSessionFullScreen()
            }
            MenuSeparator {}
            PMenuItem { text: qsTr("Disconnect"); onTriggered: appMenu.page.closed() }
        }
        MenuSeparator {}
        PMenuItem { text: qsTr("Settings…"); keys: PTheme.keys("⌘,", "Ctrl+,"); onTriggered: window.runCommand("settings") }
        PMenuItem { text: qsTr("Keyboard Shortcuts"); keys: PTheme.keys("⌘/", "Ctrl+Shift+/"); onTriggered: window.runCommand("shortcuts") }
        MenuSeparator {}
        PMenuItem { text: qsTr("Quit Phosphor"); keys: PTheme.keys("⌘Q", "Ctrl+Q"); onTriggered: window.runCommand("quit") }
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
    // Terminal recordings (.cast), from Finder, the command line or a
    // session's "Recording saved" message: each in a player window of its own.
    property var playerWindows: []
    Component { id: playerComponent; PlayerWindow {} }
    Connections {
        target: Recordings
        function onOpenRequested(path) {
            const open = window.playerWindows.find(w => w.path === path)
            if (open) { open.raise(); open.requestActivate(); return }
            const w = playerComponent.createObject(null, { transientParent: null })
            w.closing.connect(() => {
                window.playerWindows = window.playerWindows.filter(x => x !== w)
                w.destroy()
            })
            window.playerWindows = window.playerWindows.concat([w])
            w.load(path)
            w.show()
            w.raise()
            w.requestActivate()
        }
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
    // With an action (Undo), it stays a little longer and has a button.
    Rectangle {
        id: toast
        property string message
        property string actionText: ""
        property var action: null
        function show(text, actionLabel, fn) {
            message = text
            actionText = actionLabel || ""
            action = fn || null
            opacity = 1
            toastTimer.interval = action ? 6000 : 3500
            toastTimer.restart()
        }
        z: 10
        opacity: 0
        visible: opacity > 0
        anchors.horizontalCenter: content.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 28
        width: Math.min(toastText.implicitWidth + 32 + (toastAction.visible ? toastAction.width + 12 : 0), content.width - 40)
        height: 38
        radius: 19
        color: PTheme.toast
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Text {
            id: toastText
            anchors.verticalCenter: parent.verticalCenter
            x: 16
            width: Math.min(implicitWidth, parent.width - 32 - (toastAction.visible ? toastAction.width + 12 : 0))
            elide: Text.ElideMiddle
            text: toast.message
            font.pixelSize: PTheme.fontBody
            color: "#FFFFFF"
        }
        PButton {
            id: toastAction
            visible: toast.actionText !== ""
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            kind: "link"
            tint: PTheme.glow
            text: toast.actionText
            onClicked: { const f = toast.action; toast.opacity = 0; toast.action = null; if (f) f() }
        }
        Timer { id: toastTimer; interval: 3500; onTriggered: toast.opacity = 0 }
    }

    Shortcut {
        sequences: [StandardKey.New]
        onActivated: window.runCommand("new")
    }
    Shortcut {
        // With AA_MacDontSwapCtrlAndMeta, "Meta" is the Command key on macOS.
        sequences: [StandardKey.Find, Qt.platform.os === "osx" ? "Meta+K" : "Ctrl+K"]
        onActivated: { window.goHome(); home.focusSearch() }
    }
    Shortcut {
        // The session log: the same letter everywhere (⇧⌘H, Ctrl+Shift+H).
        // With Shift, so it doesn't take Ctrl+H (backspace) from a terminal.
        sequence: Qt.platform.os === "osx" ? "Meta+Shift+H" : "Ctrl+Shift+H"
        onActivated: window.runCommand("log")
    }
    Shortcut {
        sequences: Qt.platform.os === "osx" ? ["Meta+/"] : ["Ctrl+Shift+/", "Ctrl+?"]
        onActivated: window.runCommand("shortcuts")
    }
    Shortcut {
        enabled: Qt.platform.os !== "osx" // the Mac's own app menu has Quit
        sequence: "Ctrl+Q"
        onActivated: window.runCommand("quit")
    }
    Shortcut {
        sequences: [StandardKey.Preferences, Qt.platform.os === "osx" ? "Meta+," : "Ctrl+,"]
        onActivated: settings.open()
    }

    PDialog {
        id: openError
        showCancel: false
    }
}
