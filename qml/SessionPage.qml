import QtQuick
import QtQuick.Controls.Basic
import Phosphor.Core

// A live remote session: toolbar on top, remote screen below, and overlays
// for connecting, signing in and errors.
Rectangle {
    id: page
    objectName: "sessionPage" // Main finds the pane that has keyboard focus by this
    property Session session
    signal closed()
    signal toggleFullScreen()
    signal toggleSidebar()
    // Side by side: show another live session next to this one, or this one alone again.
    signal showBeside(string otherSessionId)
    signal showAlone()
    property bool sidebarShown: true
    // Side by side: shown next to another session, and whether this is the
    // one you're working in (its shortcuts are the ones that answer).
    property bool inSplit: false
    property bool active: true
    // Only the left one of two shows the sidebar button.
    property bool showSidebarButton: true
    // Side by side, only one half shows the full-screen button: it's the
    // whole window that goes full screen.
    property bool showFullScreenButton: true
    // The pane you're not working in is dimmed, so it's always clear where typing goes.
    readonly property real chromeOpacity: inSplit && !active ? 0.55 : 1
    // Narrow (side by side): Disconnect shrinks to its ✕.
    readonly property bool compact: width < 700
    readonly property bool canZoom: !isTerminal && session !== null
    readonly property var zoomLevels: [0.5, 0.75, 1, 1.25, 1.5, 2, 3]

    // Zoom so the point under `anchor` (in the view, default its middle)
    // stays where it is. 0 = fit the window.
    function setZoom(z, anchor) {
        if (!session) return
        if (session.zoomScalesRemote) { session.zoom = z; return } // RDP: Windows draws it larger
        const before = view.shownScale
        const a = anchor !== undefined ? anchor : Qt.point(flick.contentX + flick.width / 2, flick.contentY + flick.height / 2)
        const fx = a.x - flick.contentX, fy = a.y - flick.contentY
        session.zoom = z
        if (z <= 0) return
        const k = view.shownScale / before
        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, a.x * k - fx))
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, a.y * k - fy))
    }
    // What's shown now, as a zoom (RDP: Fit is 100%).
    function currentZoom() {
        if (!session) return 1
        if (session.zoomScalesRemote) return session.zoom > 0 ? session.zoom : 1
        return view.shownScale
    }
    // One step bigger (+1) or smaller (-1), from whatever is shown now.
    function stepZoom(dir) {
        if (!canZoom) return
        const now = currentZoom()
        let next = dir > 0 ? zoomLevels[zoomLevels.length - 1] : zoomLevels[0]
        if (dir > 0) { for (const z of zoomLevels) if (z > now + 0.001) { next = z; break } }
        else { for (let i = zoomLevels.length - 1; i >= 0; --i) if (zoomLevels[i] < now - 0.001) { next = zoomLevels[i]; break } }
        setZoom(next)
    }
    Shortcut {
        enabled: page.canZoom && page.visible && page.active
        sequences: Qt.platform.os === "osx" ? ["Meta+Alt+=", "Meta+Alt++"] : ["Ctrl+Alt+=", "Ctrl+Alt++"]
        onActivated: page.stepZoom(1)
    }
    Shortcut {
        enabled: page.canZoom && page.visible && page.active
        sequences: Qt.platform.os === "osx" ? ["Meta+Alt+-"] : ["Ctrl+Alt+-"]
        onActivated: page.stepZoom(-1)
    }
    Shortcut {
        enabled: page.canZoom && page.visible && page.active
        sequences: Qt.platform.os === "osx" ? ["Meta+Alt+0"] : ["Ctrl+Alt+0"]
        onActivated: page.setZoom(0)
    }
    property bool fullScreen: false
    color: "#08090A"

    readonly property string status: session ? session.status : ""
    readonly property bool isTerminal: session !== null && PTheme.isTextProto(session.proto)
    property bool filesShown: false
    // VNC: the Files panel runs over its own SSH connection to the same computer.
    readonly property bool hasFiles: session !== null && (session.proto === "ssh" || session.proto === "vnc")
    readonly property var filesConn: !isTerminal && session ? session.filesSession : null
    // Whoever is asking to sign in: the session, the jump host it goes
    // through, or the Files panel's SSH connection.
    readonly property var tunnelConn: session ? session.tunnelSession : null
    readonly property bool tunnelAsking: tunnelConn !== null && tunnelConn.status === "authenticating"
    readonly property bool filesAsking: filesConn !== null && filesConn.status === "authenticating"
    readonly property var asker: tunnelAsking ? tunnelConn : filesAsking ? filesConn : session
    readonly property string askStatus: (tunnelAsking || filesAsking) ? "authenticating" : status
    property real filesWidth: 420
    // An SSH session that has shown output keeps it on screen after it ends.
    readonly property bool keepTerminal: isTerminal && session.frameWidth > 0
                                         && (status === "connected" || status === "closed" || status === "failed")

    // Session bar: always dark, so it reads as part of the remote screen
    Rectangle {
        id: header
        width: parent.width
        height: 46
        color: "#0B0E0F"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#1F2729" }
        // Side by side: a line in the accent colour marks the session you're working in.
        Rectangle {
            visible: page.inSplit && page.active
            anchors.bottom: parent.bottom
            width: parent.width; height: 2
            color: PTheme.accent
        }

        ToolIcon {
            id: sidebarToggle
            x: 8
            visible: page.showSidebarButton
            opacity: page.chromeOpacity
            anchors.verticalCenter: parent.verticalCenter
            iconName: "sidebar"
            tip: page.sidebarShown ? qsTr("Hide sidebar") : qsTr("Show sidebar")
            onClicked: page.toggleSidebar()
        }
        Rectangle {
            id: stateDot
            anchors.left: sidebarToggle.visible ? sidebarToggle.right : parent.left
            anchors.leftMargin: sidebarToggle.visible ? 10 : 16
            opacity: page.chromeOpacity
            anchors.verticalCenter: parent.verticalCenter
            width: 8; height: 8; radius: 4
            color: page.status === "connected" ? PTheme.success
                 : (page.status === "failed" || page.status === "unsupported" || page.status === "closed") ? PTheme.danger
                 : PTheme.warning
        }
        Text {
            id: titleText
            anchors.left: stateDot.right
            anchors.leftMargin: 9
            // Never under the buttons: shorten the name when the pane is narrow.
            width: Math.min(implicitWidth, tools.x - x - 12)
            elide: Text.ElideRight
            opacity: page.chromeOpacity
            anchors.verticalCenter: parent.verticalCenter
            text: page.session ? page.session.name : ""
            font.pixelSize: PTheme.fontBody + 1
            font.weight: Font.DemiBold
            color: "#E6ECEA"
        }
        Text {
            anchors.left: titleText.right
            anchors.leftMargin: 10
            anchors.right: tools.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            opacity: page.chromeOpacity
            elide: Text.ElideRight
            text: {
                if (!page.session) return ""
                let s = page.session.host
                if (page.isTerminal) {
                    if (page.session.serverName) s = page.session.serverName
                    if (page.session.frameWidth > 0) s += "  ·  " + page.session.frameWidth + "×" + page.session.frameHeight
                    return s
                }
                if (page.session.frameWidth > 0) s += "  ·  " + page.session.frameWidth + "×" + page.session.frameHeight
                if (page.session.serverName) s += "  ·  " + page.session.serverName
                return s
            }
            font.pixelSize: PTheme.fontSmall + 1
            font.family: PTheme.monoFamily
            color: "#7F8D89"
        }

        Row {
            id: tools
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            opacity: page.chromeOpacity
            spacing: 2
            // Zoom: a menu with Fit and fixed sizes.
            Rectangle {
                id: zoomButton
                visible: page.canZoom
                enabled: page.status === "connected"
                opacity: enabled ? 1 : 0.4
                width: zoomLabel.implicitWidth + 20; height: 30
                anchors.verticalCenter: parent.verticalCenter
                radius: 6
                color: zoomMenu.opened ? Qt.alpha(PTheme.accent, 0.16) : (zoomMouse.containsMouse ? "#1C2427" : "transparent")
                Text {
                    id: zoomLabel
                    anchors.centerIn: parent
                    text: page.session && page.session.zoom > 0 ? Math.round(page.session.zoom * 100) + "%" : qsTr("Fit")
                    font.pixelSize: PTheme.fontSmall + 1
                    font.family: PTheme.monoFamily
                    color: "#A7B4B0"
                }
                MouseArea {
                    id: zoomMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: zoomMenu.popup(zoomButton, 0, zoomButton.height + 4)
                }
                ToolTip.visible: zoomMouse.containsMouse && !zoomMenu.opened
                ToolTip.delay: 500
                ToolTip.text: Qt.platform.os === "osx" ? qsTr("Zoom (⌥⌘+ / ⌥⌘− / ⌥⌘0, or pinch)")
                                                       : qsTr("Zoom (Ctrl+Alt++ / Ctrl+Alt+− / Ctrl+Alt+0)")
                Menu {
                    id: zoomMenu
                    MenuItem {
                        text: qsTr("Fit to window")
                        checkable: true
                        checked: page.session && page.session.zoom <= 0
                        onTriggered: page.setZoom(0)
                    }
                    MenuSeparator {}
                    Repeater {
                        model: page.zoomLevels
                        MenuItem {
                            required property real modelData
                            text: Math.round(modelData * 100) + "%"
                            checkable: true
                            checked: page.session && Math.abs(page.session.zoom - modelData) < 0.001
                            onTriggered: page.setZoom(modelData)
                        }
                    }
                }
            }
            // Several monitors (SPICE): which one the window shows.
            Rectangle {
                id: monitorButton
                visible: page.session !== null && page.session.displayCount > 1
                enabled: page.status === "connected"
                opacity: enabled ? 1 : 0.4
                width: monitorLabel.implicitWidth + 20; height: 30
                anchors.verticalCenter: parent.verticalCenter
                radius: 6
                color: monitorMenu.opened ? Qt.alpha(PTheme.accent, 0.16) : (monitorMouse.containsMouse ? "#1C2427" : "transparent")
                Text {
                    id: monitorLabel
                    anchors.centerIn: parent
                    text: page.session ? qsTr("Monitor %1").arg(page.session.currentDisplay + 1) : ""
                    font.pixelSize: PTheme.fontSmall + 1
                    font.family: PTheme.monoFamily
                    color: "#A7B4B0"
                }
                MouseArea {
                    id: monitorMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: monitorMenu.popup(monitorButton, 0, monitorButton.height + 4)
                }
                ToolTip.visible: monitorMouse.containsMouse && !monitorMenu.opened
                ToolTip.delay: 500
                ToolTip.text: qsTr("Which of the virtual machine's monitors to show")
                Menu {
                    id: monitorMenu
                    Repeater {
                        model: page.session ? page.session.displayCount : 0
                        MenuItem {
                            required property int index
                            text: qsTr("Monitor %1").arg(index + 1)
                            checkable: true
                            checked: page.session && page.session.currentDisplay === index
                            onTriggered: page.session.currentDisplay = index
                        }
                    }
                }
            }
            ToolIcon {
                iconName: "eye"
                tip: page.session && page.session.viewOnly ? qsTr("View only: on (click to control)") : qsTr("View only: off")
                checked: page.session && page.session.viewOnly
                enabled: page.status === "connected"
                onClicked: page.session.viewOnly = !page.session.viewOnly
            }
            ToolIcon {
                visible: page.hasFiles
                iconName: "folder"
                tip: page.filesShown ? qsTr("Hide files")
                     : page.isTerminal ? qsTr("Files on this server (SFTP)") : qsTr("Files on this computer (over SSH)")
                checked: page.filesShown
                enabled: page.status === "connected" || page.filesShown
                onClicked: page.toggleFiles()
            }
            ToolIcon {
                visible: page.isTerminal
                iconName: "copy"
                tip: Qt.platform.os === "osx" ? qsTr("Copy (⌘C)") : qsTr("Copy (Ctrl+Shift+C)")
                enabled: term.hasSelection
                onClicked: { term.copy(); term.forceActiveFocus() }
            }
            ToolIcon {
                visible: page.isTerminal
                iconName: "paste"
                tip: Qt.platform.os === "osx" ? qsTr("Paste (⌘V)") : qsTr("Paste (Ctrl+Shift+V)")
                enabled: page.status === "connected"
                onClicked: { term.paste(); term.forceActiveFocus() }
            }
            ToolIcon {
                visible: page.isTerminal
                iconName: "textsize"
                tip: (Qt.platform.os === "osx" ? qsTr("Text size: %1 px (⌘+ / ⌘−)") : qsTr("Text size: %1 px (Ctrl+Shift++ / Ctrl+Shift+−)")).arg(term.fontSize)
                onClicked: { term.fontSize = term.fontSize >= 20 ? 11 : term.fontSize + 2; term.forceActiveFocus() }
            }
            ToolIcon {
                visible: !page.isTerminal
                iconName: "ctrl-alt-del"
                tip: qsTr("Send Ctrl+Alt+Del")
                enabled: page.status === "connected"
                onClicked: page.session.sendCtrlAltDel()
            }
            // Recording: a button that turns into a red "● 0:12" while it runs.
            Rectangle {
                id: recordButton
                readonly property bool on: recorder.recording
                visible: page.session !== null && (page.isTerminal || recorder.videoAvailable)
                enabled: on || page.status === "connected"
                opacity: enabled ? 1 : 0.4
                width: on ? recordRow.implicitWidth + 18 : 32
                height: 30
                anchors.verticalCenter: parent.verticalCenter
                radius: on ? 15 : 6
                color: on ? Qt.alpha(PTheme.danger, recordMouse.containsMouse ? 0.3 : 0.2)
                          : (recordMouse.containsMouse ? "#1C2427" : "transparent")
                Row {
                    id: recordRow
                    anchors.centerIn: parent
                    spacing: 6
                    PIcon {
                        visible: !recordButton.on
                        name: "record"
                        size: 19
                        color: "#A7B4B0"
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Rectangle {
                        visible: recordButton.on
                        width: 9; height: 9; radius: 4.5
                        color: "#FF5A4E"
                        anchors.verticalCenter: parent.verticalCenter
                        SequentialAnimation on opacity {
                            running: recordButton.on
                            loops: Animation.Infinite
                            NumberAnimation { to: 0.35; duration: 700 }
                            NumberAnimation { to: 1; duration: 700 }
                        }
                    }
                    Text {
                        visible: recordButton.on
                        text: Math.floor(recorder.seconds / 60) + ":" + String(recorder.seconds % 60).padStart(2, "0")
                        font.pixelSize: PTheme.fontSmall + 1
                        font.family: PTheme.monoFamily
                        color: "#FF8A80"
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                MouseArea {
                    id: recordMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: recordButton.on ? recorder.stop() : recorder.start()
                }
                ToolTip.visible: recordMouse.containsMouse
                ToolTip.delay: 500
                ToolTip.text: recordButton.on ? qsTr("Stop recording")
                              : page.isTerminal ? qsTr("Record this session (asciinema, replays as text)")
                              : qsTr("Record this session as a video")
            }
            ToolIcon {
                id: splitButton
                visible: Sessions.count > 1 || page.inSplit
                iconName: "split"
                tip: page.inSplit ? qsTr("Show only this session") : qsTr("Side by side with another session")
                checked: page.inSplit || splitMenu.opened
                onClicked: page.inSplit ? page.showAlone() : splitMenu.popup(splitButton, 0, splitButton.height + 4)
                Menu {
                    id: splitMenu
                    MenuItem { text: qsTr("Show beside this one:"); enabled: false }
                    Repeater {
                        model: Sessions
                        MenuItem {
                            required property string sessionId
                            required property string name
                            readonly property bool other: page.session !== null && sessionId !== page.session.sessionId
                            visible: other
                            height: other ? implicitHeight : 0
                            text: name
                            onTriggered: page.showBeside(sessionId)
                        }
                    }
                }
            }
            ToolIcon {
                visible: page.showFullScreenButton
                iconName: page.fullScreen ? "collapse" : "expand"
                tip: page.fullScreen ? qsTr("Exit full screen") : qsTr("Full screen")
                onClicked: page.toggleFullScreen()
            }
            Rectangle { width: 1; height: 20; color: "#26302F"; anchors.verticalCenter: parent.verticalCenter }
            Rectangle {
                width: page.compact ? 28 : discRow.implicitWidth + 20; height: 28
                radius: 14
                anchors.verticalCenter: parent.verticalCenter
                color: discMouse.containsMouse ? Qt.alpha(PTheme.danger, 0.22) : "transparent"
                border.color: Qt.alpha(PTheme.danger, 0.5)
                Row {
                    id: discRow
                    anchors.centerIn: parent
                    spacing: 5
                    PIcon { name: "close"; size: 13; color: "#FF8A80"; anchors.verticalCenter: parent.verticalCenter }
                    Text { visible: !page.compact; text: qsTr("Disconnect"); font.pixelSize: PTheme.fontBody; color: "#FF8A80"; anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea { id: discMouse; anchors.fill: parent; hoverEnabled: true; onClicked: page.closed() }
                ToolTip.visible: page.compact && discMouse.containsMouse
                ToolTip.delay: 500
                ToolTip.text: qsTr("Disconnect")
            }
        }
    }

    // Remote screen
    Flickable {
        id: flick
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: filesPanel.visible ? filesPanel.left : parent.right
        anchors.bottom: parent.bottom
        clip: true
        interactive: false // the remote screen gets the mouse; use scrollbars or the wheel outside
        visible: page.status === "connected" && !page.isTerminal
        readonly property bool fit: page.session ? page.session.scaleToFit : true
        contentWidth: view.width
        contentHeight: view.height
        HoverHandler { id: flickHover }
        ScrollBar.vertical: ScrollBar { policy: flick.fit ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded }
        ScrollBar.horizontal: ScrollBar { policy: flick.fit ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded }

        RemoteView {
            id: view
            session: page.session
            focus: true
            clickToActivate: page.inSplit && !page.active
            width: flick.fit ? flick.width : Math.max(flick.width, zoomedWidth)
            height: flick.fit ? flick.height : Math.max(flick.height, zoomedHeight)
            // Zoomed in: holding the pointer near an edge of the window
            // slides the view that way, like macOS Screen Sharing.
            property point edgePos: Qt.point(-1, -1) // in the window, not the picture
            onPointerMoved: (pos) => edgePos = Qt.point(pos.x - flick.contentX, pos.y - flick.contentY)
            onPinched: (factor, pos) => {
                if (!page.canZoom) return
                page.setZoom(Math.max(0.25, Math.min(4, page.currentZoom() * factor)), pos)
            }
        }
    }

    // Files dragged over the remote screen
    Rectangle {
        anchors.fill: flick
        visible: flick.visible && view.dropping
        color: Qt.alpha(PTheme.glow, 0.10)
        border.color: PTheme.glow
        border.width: 3
        Rectangle {
            anchors.centerIn: parent
            width: dropText.implicitWidth + 32; height: 40; radius: 20
            color: Qt.rgba(0, 0, 0, 0.75)
            Text {
                id: dropText
                anchors.centerIn: parent
                text: page.session && page.session.proto === "rdp" ? qsTr("Drop to copy, then paste in a folder on %1").arg(page.session ? page.session.host : "")
                                           : qsTr("Drop to copy to %1").arg(page.session ? page.session.host : "")
                font.pixelSize: PTheme.fontBody + 1
                color: "#FFFFFF"
            }
        }
    }

    // How a file copy is going
    Rectangle {
        id: fileNotice
        property string text: ""
        property real progress: -1
        property bool done: false
        anchors.horizontalCenter: flick.horizontalCenter
        anchors.bottom: flick.bottom
        anchors.bottomMargin: 18
        width: Math.min(flick.width - 40, noticeText.implicitWidth + 40)
        height: 40
        radius: 20
        color: Qt.rgba(0, 0, 0, 0.8)
        border.color: Qt.alpha(PTheme.glow, 0.45)
        opacity: 0
        visible: opacity > 0 && flick.visible
        Behavior on opacity { NumberAnimation { duration: 200 } }
        Rectangle { // progress along the bottom edge
            visible: !fileNotice.done && fileNotice.progress >= 0
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.leftMargin: parent.radius
            height: 2
            width: (parent.width - 2 * parent.radius) * Math.min(1, Math.max(0, fileNotice.progress))
            color: PTheme.glow
        }
        Text {
            id: noticeText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - 40)
            text: fileNotice.text + (!fileNotice.done && fileNotice.progress > 0 ? "  " + Math.round(fileNotice.progress * 100) + "%" : "")
            elide: Text.ElideMiddle
            font.pixelSize: PTheme.fontBody
            color: "#FFFFFF"
        }
        Timer { id: noticeHide; interval: 6000; onTriggered: fileNotice.opacity = 0 }
        Connections {
            target: page.session
            ignoreUnknownSignals: true
            function onFileNotice(text, progress, done) {
                fileNotice.text = text
                fileNotice.progress = progress
                fileNotice.done = done
                fileNotice.opacity = 1
                if (done) noticeHide.restart(); else noticeHide.stop()
            }
        }
    }

    Timer {
        id: edgeScroll
        interval: 16
        repeat: true
        running: flick.visible && !flick.fit && flickHover.hovered
                 && (flick.contentWidth > flick.width || flick.contentHeight > flick.height)
        onTriggered: {
            const margin = 28, speed = 14
            // Where the pointer is in the visible part of the window
            const x = view.edgePos.x, y = view.edgePos.y
            if (x < 0 || y < 0 || x > flick.width || y > flick.height) return
            let dx = 0, dy = 0
            if (x < margin) dx = -speed * (1 - x / margin)
            else if (x > flick.width - margin) dx = speed * (1 - (flick.width - x) / margin)
            if (y < margin) dy = -speed * (1 - y / margin)
            else if (y > flick.height - margin) dy = speed * (1 - (flick.height - y) / margin)
            if (dx !== 0) flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, flick.contentX + dx))
            if (dy !== 0) flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY + dy))
        }
    }

    // SSH terminal
    TerminalView {
        id: term
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: filesPanel.visible ? filesPanel.left : parent.right
        anchors.bottom: ended.visible ? ended.top : parent.bottom
        session: page.isTerminal ? page.session : null
        visible: page.keepTerminal
        focus: page.isTerminal
        onContextMenuRequested: (x, y) => termMenu.popup(term, x, y)

        Menu {
            id: termMenu
            MenuItem { text: qsTr("Copy"); enabled: term.hasSelection; onTriggered: term.copy() }
            MenuItem {
                text: qsTr("Paste")
                enabled: !(page.session && page.session.viewOnly)
                onTriggered: term.paste()
            }
            MenuItem { text: qsTr("Select all"); onTriggered: term.selectAll() }
            MenuSeparator {}
            MenuItem { text: qsTr("Clear scrollback"); onTriggered: term.clearScrollback() }
            // Serial: some equipment (Cisco ROMMON, a boot loader) listens for a break.
            MenuItem {
                readonly property bool serial: page.session !== null && page.session.proto === "serial"
                visible: serial
                height: serial ? implicitHeight : 0
                text: qsTr("Send Break")
                enabled: page.status === "connected"
                onTriggered: page.session.sendBreak()
            }
            onClosed: term.forceActiveFocus()
        }

        // Scrollback position
        Rectangle {
            visible: term.scroll > 0
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 10
            width: scrollText.implicitWidth + 20; height: 26; radius: 13
            color: Qt.alpha(PTheme.glow, 0.16)
            border.color: Qt.alpha(PTheme.glow, 0.5)
            Text {
                id: scrollText
                anchors.centerIn: parent
                text: qsTr("%1 lines up · click to return").arg(term.scroll)
                font.pixelSize: PTheme.fontSmall + 1
                color: PTheme.glow
            }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { term.scroll = 0; term.forceActiveFocus() } }
        }
    }

    // Remote files beside the terminal
    FilesPanel {
        id: filesPanel
        anchors.top: header.bottom
        anchors.right: parent.right
        anchors.bottom: ended.visible ? ended.top : parent.bottom
        width: Math.min(page.filesWidth, page.width - 320)
        visible: page.filesShown && (page.isTerminal ? page.keepTerminal : page.status === "connected")
        files: page.isTerminal && page.session ? page.session.files : (page.filesConn ? page.filesConn.files : null)
        hasTerminal: page.isTerminal
        note: {
            const f = page.filesConn
            if (page.isTerminal || !f) return ""
            if (f.status === "connected") return ""
            if (f.status === "authenticating") return qsTr("Sign in with SSH to see the files on %1.").arg(f.host)
            if (f.status === "connecting") return qsTr("Connecting to %1 over SSH…").arg(f.host)
            return f.message !== "" ? qsTr("Files use SSH (Remote Login on a Mac). %1").arg(f.message)
                                    : qsTr("Files use SSH, and %1 isn't connected.").arg(f.host)
        }
        canRetry: page.filesConn !== null && (page.filesConn.status === "failed" || page.filesConn.status === "closed")
        onRetry: Sessions.openFiles(page.session.sessionId)
        onCloseRequested: { page.filesShown = false; (page.isTerminal ? term : view).forceActiveFocus() }
        onFocusTerminal: term.forceActiveFocus()
        Connections {
            target: page.filesConn
            function onStatusChanged() {
                if (page.filesConn.status === "connected") { filesPanel.files.clearError(); filesPanel.show() }
            }
        }

        // Drag the left edge to resize
        MouseArea {
            x: -3
            width: 7
            height: parent.height
            cursorShape: Qt.SplitHCursor
            property real startX
            property real startWidth
            onPressed: (m) => { startX = mapToItem(page, m.x, 0).x; startWidth = filesPanel.width }
            onPositionChanged: (m) => {
                const dx = mapToItem(page, m.x, 0).x - startX
                page.filesWidth = Math.max(280, Math.min(page.width - 320, startWidth - dx))
            }
        }
    }

    function toggleFiles() {
        filesShown = !filesShown
        if (filesShown && !isTerminal && (!filesConn || filesConn.status === "failed" || filesConn.status === "closed"))
            Sessions.openFiles(session.sessionId)
        if (filesShown) filesPanel.show()
        else (isTerminal ? term : view).forceActiveFocus()
    }

    // After an SSH session ends: keep the output, offer to reconnect.
    Rectangle {
        id: ended
        visible: page.keepTerminal && page.status !== "connected"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 48
        color: "#111618"
        Rectangle { width: parent.width; height: 1; color: "#1F2729" }
        Row {
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10
            Rectangle {
                width: 8; height: 8; radius: 4
                anchors.verticalCenter: parent.verticalCenter
                color: page.status === "failed" ? PTheme.danger : "#7F8D89"
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: page.session ? (page.session.message || qsTr("Disconnected")) : ""
                font.pixelSize: PTheme.fontBody
                color: "#C9D3CF"
            }
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            PButton { kind: "primary"; text: qsTr("Reconnect"); onClicked: page.session.reconnect() }
            PButton { text: qsTr("Close"); onClicked: page.closed() }
        }
    }

    // Connected: the keyboard goes there, unless it's the side-by-side pane
    // you're not working in (that would take your typing away).
    onStatusChanged: if (status === "connected" && (!inSplit || active)) (isTerminal ? term : view).forceActiveFocus()

    // Connecting / failed / unsupported overlay
    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: header.height / 2
        spacing: 14
        width: Math.min(460, parent.width - 40)
        visible: page.status !== "connected" && page.askStatus !== "authenticating" && !page.keepTerminal

        BusyIndicator {
            anchors.horizontalCenter: parent.horizontalCenter
            running: page.status === "connecting"
            visible: running
        }
        PIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: page.status === "failed" || page.status === "unsupported" || page.status === "closed"
            name: page.status === "unsupported" ? "monitor" : page.isTerminal ? "terminal" : "vnc"
            size: 42
            color: "#8A8B91"
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: page.status === "connecting" ? (page.session ? page.session.message : "")
                 : page.status === "unsupported" ? qsTr("Coming soon")
                 : page.status === "closed" ? qsTr("Disconnected")
                 : qsTr("Couldn't connect")
            font.pixelSize: PTheme.fontLarge + 1
            font.weight: Font.DemiBold
            color: "#ECECEE"
        }
        Text {
            width: parent.width
            visible: page.status !== "connecting"
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: page.session ? page.session.message : ""
            font.pixelSize: PTheme.fontBody
            color: "#A0A1A7"
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            PButton {
                visible: page.status === "failed" || page.status === "closed"
                kind: "primary"
                text: qsTr("Try again")
                onClicked: page.session.reconnect()
            }
            PButton {
                text: page.status === "connecting" ? qsTr("Cancel") : qsTr("Close")
                onClicked: page.closed()
            }
        }
    }

    // Sign-in card
    Rectangle {
        id: auth
        visible: page.askStatus === "authenticating" && page.asker && page.asker.prompt === "credentials"
        anchors.centerIn: parent
        width: 360
        height: authColumn.implicitHeight + 40
        radius: 12
        color: PTheme.surfaceRaised
        border.color: PTheme.border
        // Who is asking can change while the card is up (VNC, then its Files over SSH),
        // so fill it in again for the new one.
        property var filledFor: null
        function fill() {
            pw.text = ""
            if (page.asker !== filledFor) { userField.text = ""; filledFor = page.asker }
            if (userField.text === "" && page.asker) {
                const c = page.asker.connection
                userField.text = c && c.username ? ((c.domain ? c.domain + "\\" : "") + c.username) : ""
            }
            (userField.visible && userField.text === "" ? userField : pw).forceActiveFocus()
        }
        onVisibleChanged: if (visible) fill()
        Connections {
            target: page
            function onAskerChanged() { if (auth.visible) auth.fill() }
        }

        Column {
            id: authColumn
            anchors.fill: parent
            anchors.margins: 20
            spacing: 10
            Text {
                text: !page.asker ? ""
                      : page.asker.askKind === "passphrase" ? qsTr("Unlock your key")
                      : page.asker.askKind === "answer" ? qsTr("%1 asks a question").arg(page.asker.name)
                      : qsTr("Sign in to %1").arg(page.asker.name)
                font.pixelSize: PTheme.fontLarge
                font.weight: Font.Bold
                color: PTheme.text
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: !page.asker ? ""
                      : (page.isTerminal || page.filesAsking) ? page.asker.message
                      : page.asker.proto === "rdp"
                        ? (page.asker.message.indexOf("not accepted") >= 0
                           ? page.asker.message
                           : qsTr("Use your account on that computer. For a domain, type DOMAIN\\user."))
                      : page.asker.proto === "spice"
                        ? (page.asker.message.indexOf("not accepted") >= 0
                           ? page.asker.message
                           : qsTr("The virtual machine's console asks for its SPICE password."))
                      : page.asker.needsUsername ? qsTr("The server asks for a user name and password.")
                      : qsTr("The server asks for its VNC password.")
                color: page.asker && page.asker.message.indexOf("not accepted") >= 0 ? PTheme.danger : PTheme.textSecondary
                font.pixelSize: PTheme.fontBody
            }
            PTextField {
                id: userField
                width: parent.width
                visible: page.asker && page.asker.needsUsername
                placeholderText: qsTr("User name")
                onAccepted: pw.forceActiveFocus()
            }
            PTextField {
                id: pw
                width: parent.width
                echoMode: TextInput.Password
                placeholderText: !page.asker ? "" : page.asker.askKind === "passphrase" ? qsTr("Passphrase")
                                 : page.asker.askKind === "answer" ? qsTr("Answer") : qsTr("Password")
                onAccepted: page.submitCredentials()
            }
            CheckBox {
                id: remember
                visible: !page.asker || page.asker.askKind === "password"
                checked: true
                text: qsTr("Remember in the system keychain")
                font.pixelSize: PTheme.fontBody
                contentItem: Text {
                    text: remember.text
                    font: remember.font
                    color: PTheme.text
                    leftPadding: remember.indicator.width + 6
                    verticalAlignment: Text.AlignVCenter
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                PButton { text: qsTr("Cancel"); onClicked: page.asker.cancelCredentials() }
                PButton {
                    kind: "primary"
                    text: page.asker && page.asker.askKind === "passphrase" ? qsTr("Unlock") : qsTr("Sign in")
                    onClicked: page.submitCredentials()
                }
            }
        }
    }

    // Certificate check (RDP): who is this server?
    Rectangle {
        id: certCard
        visible: page.askStatus === "authenticating" && page.asker && page.asker.prompt === "certificate"
        readonly property var cert: page.asker ? page.asker.certificate : ({})
        readonly property bool changed: cert && cert.changed === true
        readonly property bool hostKey: cert && cert.kind === "hostkey"
        readonly property bool vncKey: cert && cert.kind === "vnckey"
        anchors.centerIn: parent
        width: 460
        height: certColumn.implicitHeight + 40
        radius: 12
        color: PTheme.surfaceRaised
        border.color: changed ? PTheme.danger : PTheme.border
        border.width: changed ? 2 : 1

        Column {
            id: certColumn
            anchors.fill: parent
            anchors.margins: 20
            spacing: 10
            Row {
                spacing: 10
                PIcon { name: "shield"; size: 22; color: certCard.changed ? PTheme.danger : PTheme.accent; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    text: (certCard.hostKey || certCard.vncKey) && certCard.changed ? qsTr("This server's key has changed")
                        : certCard.changed ? qsTr("This computer's identity has changed")
                        : certCard.cert.redirect ? qsTr("Continue to your session?")
                        : qsTr("First connection to %1").arg(certCard.cert.host || "")
                    font.pixelSize: PTheme.fontLarge
                    font.weight: Font.Bold
                    color: PTheme.text
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: certCard.vncKey
                      ? (certCard.changed
                         ? qsTr("The VNC server identifies itself with a different key than last time. That happens after a reinstall, but it can also mean someone is intercepting the connection. Only continue if you know why it changed.")
                         : qsTr("Phosphor hasn't seen this VNC server before. Check that the signature below matches the one the server shows (RealVNC Server shows it in its status window). If you trust it, Phosphor remembers it and warns you if it ever changes."))
                      : certCard.hostKey
                      ? (certCard.changed
                         ? qsTr("The server identifies itself with a different key than last time. That happens after a reinstall, but it can also mean someone is intercepting the connection. Only continue if you know why it changed.")
                         : qsTr("Phosphor hasn't seen this server before. If you trust it, its host key is saved in ~/.ssh/known_hosts (shared with the ssh command) and you'll be warned if it ever changes."))
                      : certCard.changed
                      ? qsTr("The certificate is different from the one you trusted before. That happens after a reinstall or a new certificate, but it can also mean someone is intercepting the connection. Only continue if you know why it changed.")
                      : certCard.cert.redirect
                        ? qsTr("After signing in, the server hands you over to your own session, which has its own certificate. Check that it's the computer you expect.")
                        : qsTr("Phosphor can't confirm this computer's identity yet, which is normal for home and office machines with their own certificate. If you trust it, Phosphor remembers it and warns you if it ever changes.")
                font.pixelSize: PTheme.fontBody
                color: certCard.changed ? PTheme.danger : PTheme.textSecondary
            }
            Text {
                width: parent.width
                visible: certCard.cert.mismatch === true && !certCard.changed
                wrapMode: Text.WordWrap
                text: qsTr("Note: the certificate is made out to “%1”, not to the address you used.").arg(certCard.cert.commonName || "")
                font.pixelSize: PTheme.fontBody
                color: PTheme.warning
            }
            Rectangle {
                width: parent.width
                height: details.implicitHeight + 16
                radius: 8
                color: PTheme.surface
                Column {
                    id: details
                    x: 10; y: 8
                    width: parent.width - 20
                    spacing: 3
                    Repeater {
                        model: [
                            { k: qsTr("Server"), v: (certCard.cert.host || "") + ":" + (certCard.cert.port || "") },
                            { k: qsTr("Key type"), v: certCard.cert.keyType || "" },
                            { k: qsTr("Issued to"), v: certCard.cert.commonName || certCard.cert.subject || "" },
                            { k: qsTr("Issued by"), v: certCard.cert.issuer || "" },
                            { k: certCard.vncKey ? qsTr("Signature") : qsTr("Fingerprint"), v: certCard.cert.fingerprint || "" },
                            { k: qsTr("Previously"), v: certCard.changed ? (certCard.cert.oldFingerprint || "") : "" },
                        ]
                        Row {
                            required property var modelData
                            visible: modelData.v !== "" && modelData.v !== ":"
                            width: details.width
                            spacing: 8
                            Text { width: 78; text: modelData.k; font.pixelSize: PTheme.fontSmall + 1; color: PTheme.textTertiary }
                            Text {
                                width: parent.width - 86
                                text: modelData.v
                                wrapMode: Text.WrapAnywhere
                                font.pixelSize: PTheme.fontSmall + 1
                                font.family: PTheme.monoFamily
                                color: PTheme.text
                            }
                        }
                    }
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                PButton { text: qsTr("Don't connect"); onClicked: page.asker.answerCertificate(0) }
                PButton { text: qsTr("Only this time"); onClicked: page.asker.answerCertificate(2) }
                PButton {
                    kind: "primary"
                    text: certCard.changed ? qsTr("Trust the new one") : qsTr("Trust and connect")
                    onClicked: page.asker.answerCertificate(1)
                }
            }
        }
    }

    SessionRecorder {
        id: recorder
        session: page.session
        onFinished: (path, error) => recordNotice.show(path, error)
    }

    // After a recording: where it went (with a way to find it), or why not.
    Rectangle {
        id: recordNotice
        property string path
        property string error
        function show(p, e) { path = p; error = e; opacity = 1; recordNoticeTimer.restart() }
        z: 20
        opacity: 0
        visible: opacity > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        width: Math.min(recordNoticeRow.implicitWidth + 28, parent.width - 40)
        height: 38
        radius: 19
        color: PTheme.dark ? "#2A3336" : "#1F2628"
        Behavior on opacity { NumberAnimation { duration: 180 } }
        HoverHandler { id: recordNoticeHover }
        Row {
            id: recordNoticeRow
            anchors.centerIn: parent
            spacing: 12
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, recordNotice.parent.width - 160)
                elide: Text.ElideMiddle
                text: recordNotice.error !== "" ? recordNotice.error
                      : qsTr("Recording saved: %1").arg(recordNotice.path.split("/").pop())
                font.pixelSize: PTheme.fontBody
                color: recordNotice.error !== "" ? "#FF8A80" : "#FFFFFF"
            }
            // Terminal recordings play in Phosphor itself.
            Text {
                visible: recordNotice.error === "" && recordNotice.path.toLowerCase().endsWith(".cast")
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Play")
                font.pixelSize: PTheme.fontBody
                font.underline: playMouse.containsMouse
                color: PTheme.glow
                MouseArea {
                    id: playMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { Recordings.open(recordNotice.path); recordNotice.opacity = 0 }
                }
            }
            Text {
                visible: recordNotice.error === ""
                anchors.verticalCenter: parent.verticalCenter
                text: Qt.platform.os === "osx" ? qsTr("Show in Finder") : qsTr("Show")
                font.pixelSize: PTheme.fontBody
                font.underline: showMouse.containsMouse
                color: PTheme.glow
                MouseArea {
                    id: showMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { recorder.showLastFile(); recordNotice.opacity = 0 }
                }
            }
        }
        Timer {
            id: recordNoticeTimer
            interval: 8000
            onTriggered: if (recordNoticeHover.hovered) restart(); else recordNotice.opacity = 0
        }
    }

    function submitCredentials() {
        asker.provideCredentials(userField.text, pw.text, remember.checked)
    }

    component ToolIcon: Rectangle {
        id: tool
        property string iconName
        property string tip
        property bool checked: false
        signal clicked()
        width: 32; height: 30
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        radius: 6
        opacity: enabled ? 1 : 0.4
        color: checked ? Qt.alpha(PTheme.accent, 0.16) : (toolMouse.containsMouse ? "#1C2427" : "transparent")
        PIcon {
            anchors.centerIn: parent
            name: tool.iconName
            size: 19
            color: tool.checked ? PTheme.glow : "#A7B4B0"
        }
        MouseArea {
            id: toolMouse
            anchors.fill: parent
            hoverEnabled: true
            onClicked: tool.clicked()
        }
        ToolTip.visible: toolMouse.containsMouse
        ToolTip.delay: 500
        ToolTip.text: tip
    }
}
