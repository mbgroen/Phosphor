import QtQuick
import QtQuick.Controls.Basic
import QtCore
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
    // Drawn larger by the server, nothing below 100%: Windows won't draw smaller.
    readonly property var zoomLevels: session && session.zoomScalesRemote ? [1, 1.25, 1.5, 2, 3] : [0.5, 0.75, 1, 1.25, 1.5, 2, 3]

    // Zoom so the point under `anchor` (in the view, default its middle)
    // stays where it is. 0 = fit the window.
    function setZoom(z, anchor) {
        if (!session) return
        if (session.zoomScalesRemote) { session.zoom = z; return } // the server draws it larger
        const before = view.shownScale
        const a = anchor !== undefined ? anchor : Qt.point(flick.contentX + flick.width / 2, flick.contentY + flick.height / 2)
        const fx = a.x - flick.contentX, fy = a.y - flick.contentY
        // The remote pixel under the anchor. While the picture is smaller
        // than the view it's centred in it, so allow for the margins.
        const fw = session.frameWidth, fh = session.frameHeight
        const rx = Math.max(0, Math.min(fw, (a.x - Math.max(0, (view.width - fw * before) / 2)) / before))
        const ry = Math.max(0, Math.min(fh, (a.y - Math.max(0, (view.height - fh * before) / 2)) / before))
        session.zoom = z
        if (z <= 0) return
        const k = view.shownScale
        const nx = Math.max(0, (view.width - fw * k) / 2) + rx * k
        const ny = Math.max(0, (view.height - fh * k) / 2) + ry * k
        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, nx - fx))
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, ny - fy))
    }
    // Where the pointer is on the remote screen (in the view), if it's over
    // it; otherwise undefined, which zooms around the middle.
    function pointerAnchor() {
        if (!view.pointerInside || view.edgePos.x < 0) return undefined
        return Qt.point(view.edgePos.x + flick.contentX, view.edgePos.y + flick.contentY)
    }
    // Smart zoom: Fit ⇄ 100%, around the point under the pointer. When
    // the remote screen already fits at about 100% (RDP and SPICE follow the
    // window), 200% instead, so there's always a step to see.
    readonly property real smartZoom: session && session.zoom <= 0 && (session.zoomScalesRemote || Math.abs(view.shownScale * session.pixelRatio - 1) < 0.1) ? 2 : 1
    function toggleFit(anchor) {
        if (!canZoom || status !== "connected") return
        if (session.zoom > 0) setZoom(0)
        else setZoom(smartZoom, anchor)
    }
    // What's shown now, as a zoom (1 = 100%).
    function currentZoom() {
        if (!session) return 1
        if (session.zoomScalesRemote) return session.zoom > 0 ? session.zoom : 1
        return view.shownScale * session.pixelRatio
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
        onActivated: page.toggleFit(page.pointerAnchor())
    }
    // Move around a zoomed-in screen with the keyboard: half a window a press.
    function panBy(fx, fy) {
        if (!flick.scrolls) return
        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, flick.contentX + fx * flick.width / 2))
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY + fy * flick.height / 2))
    }
    Shortcut {
        enabled: flick.scrolls && page.visible && page.active
        sequences: Qt.platform.os === "osx" ? ["Meta+Alt+Left"] : ["Ctrl+Alt+Left"]
        onActivated: page.panBy(-1, 0)
    }
    Shortcut {
        enabled: flick.scrolls && page.visible && page.active
        sequences: Qt.platform.os === "osx" ? ["Meta+Alt+Right"] : ["Ctrl+Alt+Right"]
        onActivated: page.panBy(1, 0)
    }
    Shortcut {
        enabled: flick.scrolls && page.visible && page.active
        sequences: Qt.platform.os === "osx" ? ["Meta+Alt+Up"] : ["Ctrl+Alt+Up"]
        onActivated: page.panBy(0, -1)
    }
    Shortcut {
        enabled: flick.scrolls && page.visible && page.active
        sequences: Qt.platform.os === "osx" ? ["Meta+Alt+Down"] : ["Ctrl+Alt+Down"]
        onActivated: page.panBy(0, 1)
    }
    property bool fullScreen: false
    color: PTheme.chromeBg

    readonly property string status: session ? session.status : ""
    readonly property bool isTerminal: session !== null && PTheme.isTextProto(session.proto)
    property bool filesShown: false
    // Every session has Files. Beside a remote screen (VNC, RDP, SPICE) the
    // panel runs over its own SSH connection to the same computer.
    readonly property bool hasFiles: session !== null && session.proto !== "serial"
    readonly property var filesConn: !isTerminal && session ? session.filesSession : null
    // Whoever is asking to sign in: the session, the jump host it goes
    // through, the Files panel's SSH connection, or the jump host that goes through.
    readonly property var tunnelConn: session ? session.tunnelSession : null
    readonly property bool tunnelAsking: tunnelConn !== null && tunnelConn.status === "authenticating"
    readonly property bool filesAsking: filesConn !== null && filesConn.status === "authenticating"
    readonly property var filesTunnel: filesConn ? filesConn.tunnelSession : null
    readonly property bool filesTunnelAsking: filesTunnel !== null && filesTunnel.status === "authenticating"
    readonly property var asker: tunnelAsking ? tunnelConn : filesTunnelAsking ? filesTunnel : filesAsking ? filesConn : session
    readonly property string askStatus: (tunnelAsking || filesTunnelAsking || filesAsking) ? "authenticating" : status
    property real filesWidth: 420
    // An SSH session that has shown output keeps it on screen after it ends.
    readonly property bool keepTerminal: isTerminal && session.frameWidth > 0
                                         && (status === "connected" || status === "closed" || status === "failed")

    // Session bar: always dark, so it reads as part of the remote screen
    Rectangle {
        id: header
        width: parent.width
        height: 46
        color: PTheme.chromeBar
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: PTheme.chromeLine }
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
            font.family: PTheme.fontFamily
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
            color: PTheme.chromeText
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
            color: PTheme.chromeTextTertiary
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
                color: zoomMenu.opened ? Qt.alpha(PTheme.accent, 0.16) : (zoomMouse.containsMouse ? PTheme.chromeHover : "transparent")
                Text {
                    id: zoomLabel
                    anchors.centerIn: parent
                    text: page.session && page.session.zoom > 0 ? Math.round(page.session.zoom * 100) + "%" : qsTr("Fit")
                    font.pixelSize: PTheme.fontSmall + 1
                    font.family: PTheme.monoFamily
                    color: PTheme.chromeTextSecondary
                }
                MouseArea {
                    id: zoomMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: zoomMenu.popup(zoomButton, 0, zoomButton.height + 4)
                }
                activeFocusOnTab: true
                Accessible.role: Accessible.ButtonMenu
                Accessible.name: qsTr("Zoom: %1").arg(zoomLabel.text)
                Accessible.onPressAction: zoomMenu.popup(zoomButton, 0, zoomButton.height + 4)
                Keys.onReturnPressed: zoomMenu.popup(zoomButton, 0, zoomButton.height + 4)
                Keys.onSpacePressed: zoomMenu.popup(zoomButton, 0, zoomButton.height + 4)
                FocusRing { shown: zoomButton.activeFocus; gap: 0; cornerRadius: 6 }
                ToolTip.visible: zoomMouse.containsMouse && !zoomMenu.opened
                ToolTip.delay: 500
                ToolTip.text: Qt.platform.os === "osx" ? qsTr("Zoom (⌥⌘+ / ⌥⌘−, or pinch). ⌥⌘0 or a two-finger double tap switches between Fit and a closer look.")
                                                       : qsTr("Zoom (Ctrl+Alt++ / Ctrl+Alt+−). Ctrl+Alt+0 switches between Fit and a closer look.")
                Menu {
                    id: zoomMenu
                    // Smart zoom, same as ⌥⌘0.
                    PMenuItem {
                        text: page.session && page.session.zoom > 0 ? qsTr("Back to Fit")
                              : qsTr("Zoom to %1%").arg(Math.round(page.smartZoom * 100))
                        keys: PTheme.keys("⌥⌘0", "Ctrl+Alt+0")
                        onTriggered: page.toggleFit()
                    }
                    MenuSeparator {}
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
                            checked: page.session !== null && page.session.zoom > 0 && Math.abs(page.session.zoom - modelData) < 0.001
                            onTriggered: page.setZoom(modelData)
                        }
                    }
                    // How to move around once zoomed in; the same for every session
                    // (not when the server draws larger: then it always fits).
                    MenuSeparator {
                        visible: page.session !== null && !page.session.zoomScalesRemote
                        height: visible ? implicitHeight : 0
                    }
                    MenuItem {
                        visible: page.session !== null && !page.session.zoomScalesRemote
                        height: visible ? implicitHeight : 0
                        text: qsTr("Pan at Window Edges")
                        checkable: true
                        checked: Prefs.panAtEdges
                        onTriggered: Prefs.panAtEdges = checked
                    }
                    MenuItem {
                        visible: page.session !== null && !page.session.zoomScalesRemote
                        height: visible ? implicitHeight : 0
                        text: qsTr("Show Overview Map")
                        checkable: true
                        checked: Prefs.showOverview
                        onTriggered: Prefs.showOverview = checked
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
                color: monitorMenu.opened ? Qt.alpha(PTheme.accent, 0.16) : (monitorMouse.containsMouse ? PTheme.chromeHover : "transparent")
                Text {
                    id: monitorLabel
                    anchors.centerIn: parent
                    text: page.session ? qsTr("Monitor %1").arg(page.session.currentDisplay + 1) : ""
                    font.pixelSize: PTheme.fontSmall + 1
                    font.family: PTheme.monoFamily
                    color: PTheme.chromeTextSecondary
                }
                MouseArea {
                    id: monitorMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: monitorMenu.popup(monitorButton, 0, monitorButton.height + 4)
                }
                activeFocusOnTab: true
                Accessible.role: Accessible.ButtonMenu
                Accessible.name: monitorLabel.text
                Accessible.onPressAction: monitorMenu.popup(monitorButton, 0, monitorButton.height + 4)
                Keys.onReturnPressed: monitorMenu.popup(monitorButton, 0, monitorButton.height + 4)
                Keys.onSpacePressed: monitorMenu.popup(monitorButton, 0, monitorButton.height + 4)
                FocusRing { shown: monitorButton.activeFocus; gap: 0; cornerRadius: 6 }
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
            // View only stays in the bar only while it's on, as a reminder
            // and a quick way back; it's in the "…" menu otherwise.
            ToolIcon {
                visible: page.session !== null && page.session.viewOnly
                iconName: "eye"
                tip: qsTr("View only: on (click to control)")
                checked: true
                enabled: page.status === "connected"
                onClicked: page.toggleViewOnly()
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
                visible: false // in the "…" menu
                iconName: "textsize"
                tip: (Qt.platform.os === "osx" ? qsTr("Text size: %1 px (⌘+ / ⌘−)") : qsTr("Text size: %1 px (Ctrl+Shift++ / Ctrl+Shift+−)")).arg(term.fontSize)
                onClicked: { term.fontSize = term.fontSize >= 20 ? 11 : term.fontSize + 2; term.forceActiveFocus() }
            }
            ToolIcon {
                visible: false // in the "…" menu
                iconName: "ctrl-alt-del"
                tip: qsTr("Send Ctrl+Alt+Del")
                enabled: page.status === "connected"
                onClicked: page.session.sendCtrlAltDel()
            }
            // Recording: a button that turns into a red "● 0:12" while it runs.
            Rectangle {
                id: recordButton
                readonly property bool on: recorder.recording
                // Shown while recording (with the time); start it from the "…" menu.
                visible: on
                enabled: on || page.status === "connected"
                opacity: enabled ? 1 : 0.4
                width: on ? recordRow.implicitWidth + 18 : 32
                height: 30
                anchors.verticalCenter: parent.verticalCenter
                radius: on ? 15 : 6
                color: on ? Qt.alpha(PTheme.danger, recordMouse.containsMouse ? 0.3 : 0.2)
                          : (recordMouse.containsMouse ? PTheme.chromeHover : "transparent")
                Row {
                    id: recordRow
                    anchors.centerIn: parent
                    spacing: 6
                    PIcon {
                        visible: !recordButton.on
                        name: "record"
                        size: 19
                        color: PTheme.chromeTextSecondary
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Rectangle {
                        visible: recordButton.on
                        width: 9; height: 9; radius: 4.5
                        color: PTheme.chromeRecord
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
                        color: PTheme.chromeDanger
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
                // While side by side it's the way back; start it from the "…" menu.
                visible: page.inSplit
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
            // Everything used now and then: in one menu.
            ToolIcon {
                id: moreButton
                iconName: "more"
                tip: qsTr("More")
                checked: moreMenu.opened
                onClicked: moreMenu.popup(moreButton, 0, moreButton.height + 4)
                Menu {
                    id: moreMenu
                    delegate: PMenuItem {}
                    PMenuItem {
                        iconName: "eye"
                        text: qsTr("View Only")
                        visible: !page.isTerminal
                        height: visible ? implicitHeight : 0
                        checkable: true
                        checked: page.session !== null && page.session.viewOnly
                        enabled: page.status === "connected"
                        onTriggered: page.toggleViewOnly()
                    }
                    PMenuItem {
                        iconName: "ctrl-alt-del"
                        text: qsTr("Send Ctrl+Alt+Del")
                        visible: !page.isTerminal
                        height: visible ? implicitHeight : 0
                        enabled: page.status === "connected"
                        onTriggered: page.session.sendCtrlAltDel()
                    }
                    PMenuItem {
                        iconName: "textsize"
                        text: qsTr("Larger Text")
                        keys: PTheme.keys("⌘+", "Ctrl+Shift++")
                        visible: page.isTerminal
                        height: visible ? implicitHeight : 0
                        onTriggered: { term.fontSize = Math.min(28, term.fontSize + 1); term.forceActiveFocus() }
                    }
                    PMenuItem {
                        iconName: "textsize"
                        text: qsTr("Smaller Text")
                        keys: PTheme.keys("⌘−", "Ctrl+Shift+−")
                        visible: page.isTerminal
                        height: visible ? implicitHeight : 0
                        onTriggered: { term.fontSize = Math.max(9, term.fontSize - 1); term.forceActiveFocus() }
                    }
                    MenuSeparator {}
                    PMenuItem {
                        iconName: "record"
                        text: recorder.recording ? qsTr("Stop Recording")
                              : page.isTerminal ? qsTr("Record Session") : qsTr("Record Session as Video")
                        visible: page.session !== null && (page.isTerminal || recorder.videoAvailable)
                        height: visible ? implicitHeight : 0
                        enabled: recorder.recording || page.status === "connected"
                        onTriggered: page.toggleRecording()
                    }
                    Menu {
                        id: besideMenu
                        property string iconName: "split"
                        title: qsTr("Side by Side With")
                        enabled: Sessions.count > 1 && !page.inSplit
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
                    PMenuItem {
                        iconName: "split"
                        text: qsTr("Show Only This Session")
                        visible: page.inSplit
                        height: visible ? implicitHeight : 0
                        onTriggered: page.showAlone()
                    }
                }
            }
            ToolIcon {
                visible: page.showFullScreenButton
                iconName: page.fullScreen ? "collapse" : "expand"
                tip: page.fullScreen ? qsTr("Exit full screen") : qsTr("Full screen")
                onClicked: page.toggleFullScreen()
            }
            Rectangle { width: 1; height: 20; color: PTheme.chromeDivider; anchors.verticalCenter: parent.verticalCenter }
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
                    PIcon { name: "close"; size: 13; color: PTheme.chromeDanger; anchors.verticalCenter: parent.verticalCenter }
                    Text { font.family: PTheme.fontFamily; visible: !page.compact; text: qsTr("Disconnect"); font.pixelSize: PTheme.fontBody; color: PTheme.chromeDanger; anchors.verticalCenter: parent.verticalCenter }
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
        // The remote screen gets the mouse. Zoomed in, you move around by
        // resting the pointer near an edge or with the overview map.
        interactive: false
        visible: page.status === "connected" && !page.isTerminal
        readonly property bool fit: page.session ? page.session.scaleToFit : true
        // Zoomed in, with more remote screen than fits: there's somewhere to go.
        readonly property bool scrolls: visible && !fit && page.session !== null
                                        && (contentWidth > width + 0.5 || contentHeight > height + 0.5)
        contentWidth: view.width
        contentHeight: view.height
        onContentXChanged: if (scrolls) overview.wake()
        onContentYChanged: if (scrolls) overview.wake()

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
            onSmartZoomed: (pos) => page.toggleFit(pos)
        }
    }

    // Where you are on a zoomed-in screen: thin bars along the bottom and
    // right. Only an indication; they can't be clicked or dragged, so in
    // full screen there's nothing to hit next to the Dock.
    Item {
        anchors.fill: flick
        visible: flick.scrolls
        readonly property real inset: 4
        readonly property real thickness: 3
        Rectangle {
            visible: flick.contentWidth > flick.width + 0.5
            readonly property real track: parent.width - 2 * parent.inset - parent.thickness - 4
            x: parent.inset + track * flick.contentX / flick.contentWidth
            y: parent.height - parent.inset - height
            width: Math.max(16, track * flick.width / flick.contentWidth)
            height: parent.thickness
            radius: height / 2
            color: Qt.rgba(1, 1, 1, 0.55)
            border.color: Qt.rgba(0, 0, 0, 0.35)
            border.width: 0.5
        }
        Rectangle {
            visible: flick.contentHeight > flick.height + 0.5
            readonly property real track: parent.height - 2 * parent.inset - parent.thickness - 4
            x: parent.width - parent.inset - width
            y: parent.inset + track * flick.contentY / flick.contentHeight
            width: parent.thickness
            height: Math.max(16, track * flick.height / flick.contentHeight)
            radius: width / 2
            color: Qt.rgba(1, 1, 1, 0.55)
            border.color: Qt.rgba(0, 0, 0, 0.35)
            border.width: 0.5
        }
    }

    // Overview map: the whole remote screen, small, in a bottom corner, with
    // a frame round the part in the window. It appears in the corner away
    // from the pointer (and stays there while it's shown, so you can reach
    // it), so it doesn't cover what you're working on, such as a Windows
    // clock and tray in the bottom right. Drag the frame or
    // click in the map to go there. It fades away when nothing moves, and
    // comes back while the view slides or when the pointer rests on it.
    Item {
        id: overview
        readonly property bool enabledHere: flick.scrolls && Prefs.showOverview
        // Awake: something moved a moment ago. Peeked: the pointer rested on it.
        property bool awake: false
        property bool peeked: false
        readonly property bool shown: enabledHere && (awake || peeked || mapMouse.pressed)
        readonly property real aspect: view.height > 0 ? view.width / view.height : 1
        readonly property real maxW: Math.min(220, flick.width * 0.28)
        readonly property real maxH: Math.min(150, flick.height * 0.28)
        width: Math.round(Math.min(maxW, maxH * aspect))
        height: Math.round(width / aspect)
        // Which bottom corner: picked while it's hidden, kept while it's shown.
        property bool onLeft: false
        x: onLeft ? flick.x + 18 : flick.x + flick.width - width - 18
        anchors.bottom: flick.bottom
        anchors.bottomMargin: 18
        // Stays "visible" while faded out, so resting the pointer on it is noticed.
        visible: enabledHere
        opacity: shown ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: overview.shown ? 120 : 350 } }

        function wake() {
            if (!enabledHere) return
            if (!shown) placeAwayFromPointer()
            awake = true
            idle.restart()
        }
        function placeAwayFromPointer() {
            if (view.pointerInside && view.edgePos.x >= 0) onLeft = view.edgePos.x > flick.width / 2
        }
        // While the pointer is on the map, it stays.
        Connections {
            target: mapHover
            function onHoveredChanged() { if (mapHover.hovered && overview.shown) idle.restart() }
        }
        Timer { id: idle; interval: 2000; onTriggered: overview.awake = false }
        onEnabledHereChanged: if (!enabledHere) { awake = false; peeked = false }

        // The pointer rests on the (hidden) map for a moment: show it. Not
        // straight away, so a click there on the remote screen still lands.
        HoverHandler { id: mapHover; enabled: overview.enabledHere }
        // 0.8 s, so resting on a tray icon or a button there doesn't bring it up.
        Timer {
            interval: 800
            running: mapHover.hovered && !overview.shown && !edgeScroll.panning
            onTriggered: overview.peeked = true
        }
        Connections {
            target: mapHover
            function onHoveredChanged() {
                if (!mapHover.hovered && overview.peeked) { overview.peeked = false; overview.wake() }
            }
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: 6
            color: Qt.rgba(0, 0, 0, 0.6)
            border.color: Qt.rgba(1, 1, 1, 0.22)
        }
        // The whole remote screen, small, redrawn a few times a second.
        RemoteView {
            anchors.fill: parent
            thumbnail: true
            session: overview.enabledHere ? page.session : null
            visible: overview.opacity > 0 // nothing to draw while it's faded out
        }
        // Darken what's outside the window's part, so the frame stands out on
        // any picture (a green wallpaper included).
        Rectangle { x: 0; y: 0; width: parent.width; height: viewFrame.y; color: Qt.rgba(0, 0, 0, 0.35) }
        Rectangle { x: 0; y: viewFrame.y + viewFrame.height; width: parent.width; height: parent.height - y; color: Qt.rgba(0, 0, 0, 0.35) }
        Rectangle { x: 0; y: viewFrame.y; width: viewFrame.x; height: viewFrame.height; color: Qt.rgba(0, 0, 0, 0.35) }
        Rectangle { x: viewFrame.x + viewFrame.width; y: viewFrame.y; width: parent.width - x; height: viewFrame.height; color: Qt.rgba(0, 0, 0, 0.35) }
        // The part that's in the window: a dark outline round a glowing one.
        Rectangle {
            x: viewFrame.x - 1; y: viewFrame.y - 1
            width: viewFrame.width + 2; height: viewFrame.height + 2
            radius: 3
            color: "transparent"
            border.color: Qt.rgba(0, 0, 0, 0.6)
            border.width: 1
        }
        Rectangle {
            id: viewFrame
            x: overview.width * flick.contentX / Math.max(1, flick.contentWidth)
            y: overview.height * flick.contentY / Math.max(1, flick.contentHeight)
            width: Math.min(overview.width, overview.width * flick.width / Math.max(1, flick.contentWidth))
            height: Math.min(overview.height, overview.height * flick.height / Math.max(1, flick.contentHeight))
            color: Qt.alpha(PTheme.glow, 0.08)
            border.color: PTheme.glow
            border.width: 1.5
            radius: 2
        }
        MouseArea {
            id: mapMouse
            anchors.fill: parent
            // Only while it's there to see: hidden, clicks go to the remote screen.
            enabled: overview.shown
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            preventStealing: true
            property point grab
            function moveTo(mx, my) {
                const cx = (mx - grab.x) / overview.width * flick.contentWidth
                const cy = (my - grab.y) / overview.height * flick.contentHeight
                flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, cx))
                flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, cy))
            }
            onPressed: (m) => {
                const inFrame = m.x >= viewFrame.x && m.x <= viewFrame.x + viewFrame.width
                             && m.y >= viewFrame.y && m.y <= viewFrame.y + viewFrame.height
                // On the frame: drag it from where you took it. Elsewhere: centre it there.
                grab = inFrame ? Qt.point(m.x - viewFrame.x, m.y - viewFrame.y)
                               : Qt.point(viewFrame.width / 2, viewFrame.height / 2)
                moveTo(m.x, m.y)
            }
            onPositionChanged: (m) => moveTo(m.x, m.y)
            onReleased: { overview.wake(); view.forceActiveFocus() }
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
                font.family: PTheme.fontFamily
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
            font.family: PTheme.fontFamily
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

    // Zoomed in: rest the pointer near an edge of the window and the view
    // slides that way. The zone starts well inside the window, and the
    // slide is at full speed before the very edge, so in full screen you
    // needn't go where the Dock or the menu bar would appear. It waits a
    // moment first, so passing by doesn't move anything, and holds still
    // while a mouse button is down (dragging something on the remote screen).
    Timer {
        id: edgeScroll
        interval: 16
        repeat: true
        running: flick.scrolls && view.pointerInside && Prefs.panAtEdges && !view.buttonsHeld && !mapMouse.pressed
        property real enteredAt: 0 // when the pointer came into the zone; 0 = not in it
        property bool panning: false
        property point lastPos: Qt.point(-1, -1)
        onRunningChanged: { enteredAt = 0; panning = false }
        onTriggered: {
            // px from the window edge where it starts: at most 60, and at most
            // 12% of that side, so a narrow pane (side by side) isn't mostly zone.
            const zoneX = Math.max(26, Math.min(60, flick.width * 0.12))
            const zoneY = Math.max(26, Math.min(60, flick.height * 0.12))
            const fullAt = 14     // px from the edge where it's at full speed
            const maxSpeed = 16   // px per tick at full speed (about 1000 px a second)
            const wait = 300      // ms in the zone before it moves
            const x = view.edgePos.x, y = view.edgePos.y
            const w = flick.width, h = flick.height
            // 0 outside the zone, rising smoothly to 1 near the edge.
            function push(d, zone) {
                if (d >= zone) return 0
                const t = Math.max(0, Math.min(1, (zone - d) / (zone - fullAt)))
                return t * t * (3 - 2 * t)
            }
            let dx = 0, dy = 0
            if (x >= 0 && y >= 0 && x <= w && y <= h) {
                const maxX = flick.contentWidth - w, maxY = flick.contentHeight - h
                // Only towards a side there's more of the screen on.
                if (x < zoneX && flick.contentX > 0) dx = -push(x, zoneX)
                else if (x > w - zoneX && flick.contentX < maxX) dx = push(w - x, zoneX)
                if (y < zoneY && flick.contentY > 0) dy = -push(y, zoneY)
                else if (y > h - zoneY && flick.contentY < maxY) dy = push(h - y, zoneY)
                // Resting on the map while it's shown is for the map, unless
                // already sliding. Hidden, its corner pans like any other.
                if (!panning && overview.shown && overview.contains(overview.mapFromItem(flick, x, y))) { dx = 0; dy = 0 }
            }
            const moved = Math.abs(x - lastPos.x) + Math.abs(y - lastPos.y)
            lastPos = Qt.point(x, y)
            if (dx === 0 && dy === 0) { enteredAt = 0; panning = false; return }
            const now = Date.now()
            // Still on the move (passing along the edge, say): start waiting again.
            if (enteredAt === 0 || (!panning && moved > 3)) { enteredAt = now; return }
            if (now - enteredAt < wait) return
            panning = true
            // Ease in over the first 200 ms of sliding rather than jumping to speed.
            const ease = Math.min(1, (now - enteredAt - wait) / 200)
            const k = maxSpeed * ease
            if (dx !== 0) flick.contentX = Math.max(0, Math.min(flick.contentWidth - w, flick.contentX + dx * k))
            if (dy !== 0) flick.contentY = Math.max(0, Math.min(flick.contentHeight - h, flick.contentY + dy * k))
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
                font.family: PTheme.fontFamily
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
            // RDP and SPICE move files without SSH: say how.
            const other = page.session.proto === "rdp" || page.session.proto === "spice"
                ? qsTr("You can still drag files onto the window to copy them there, or copy and paste them.") + " "
                : ""
            const how = page.session.proto === "rdp"
                ? qsTr("To browse the files on %1, turn on SSH there (OpenSSH Server on Windows).").arg(f.host)
                : qsTr("Files use SSH (Remote Login on a Mac).")
            return other + how + (f.message !== "" ? "\n\n" + f.message : "")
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

    // Used by the "…" menu.
    function toggleViewOnly() { if (session && status === "connected") session.viewOnly = !session.viewOnly }
    function sendCtrlAltDel() { if (session && status === "connected" && !isTerminal) session.sendCtrlAltDel() }
    function toggleRecording() {
        if (recorder.recording) recorder.stop()
        else if (status === "connected") recorder.start()
    }
    readonly property bool recording: recorder.recording
    readonly property bool canRecord: session !== null && (isTerminal || recorder.videoAvailable)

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
        color: PTheme.chromeBar
        Rectangle { width: parent.width; height: 1; color: PTheme.chromeLine }
        Row {
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10
            Rectangle {
                width: 8; height: 8; radius: 4
                anchors.verticalCenter: parent.verticalCenter
                color: page.status === "failed" ? PTheme.danger : PTheme.chromeTextTertiary
            }
            Text {
                font.family: PTheme.fontFamily
                anchors.verticalCenter: parent.verticalCenter
                text: page.session ? (page.session.message || qsTr("Disconnected")) : ""
                font.pixelSize: PTheme.fontBody
                color: PTheme.chromeText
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
            color: PTheme.chromeTextTertiary
        }
        Text {
            font.family: PTheme.fontFamily
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: page.status === "connecting" ? (page.session ? page.session.message : "")
                 : page.status === "unsupported" ? qsTr("Coming soon")
                 : page.status === "closed" ? qsTr("Disconnected")
                 : qsTr("Couldn't connect")
            font.pixelSize: PTheme.fontLarge + 1
            font.weight: Font.DemiBold
            color: PTheme.chromeText
        }
        Text {
            font.family: PTheme.fontFamily
            width: parent.width
            visible: page.status !== "connecting"
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: page.session ? page.session.message : ""
            font.pixelSize: PTheme.fontBody
            color: PTheme.chromeTextSecondary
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
                font.family: PTheme.fontFamily
                text: !page.asker ? ""
                      : page.asker.askKind === "passphrase" ? qsTr("Unlock your key")
                      : page.asker.askKind === "answer" ? qsTr("%1 asks a question").arg(page.asker.name)
                      : qsTr("Sign in to %1").arg(page.asker.name)
                font.pixelSize: PTheme.fontLarge
                font.weight: Font.Bold
                color: PTheme.text
            }
            Text {
                font.family: PTheme.fontFamily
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
        // Take the keyboard, so Return and Escape answer the card.
        onVisibleChanged: if (visible) certColumn.forceActiveFocus()

        Column {
            id: certColumn
            anchors.fill: parent
            anchors.margins: 20
            spacing: 10
            Row {
                spacing: 10
                PIcon { name: "shield"; size: 22; color: certCard.changed ? PTheme.danger : PTheme.accent; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    font.family: PTheme.fontFamily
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
                font.family: PTheme.fontFamily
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
                font.family: PTheme.fontFamily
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
                            Text { font.family: PTheme.fontFamily; width: 78; text: modelData.k; font.pixelSize: PTheme.fontSmall + 1; color: PTheme.textTertiary }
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
            // A key that changed may mean someone is in between: then the
            // safe answer is the main button (and Return), and trusting the
            // new key is a red button you have to reach on purpose.
            Row {
                anchors.right: parent.right
                spacing: 8
                PButton {
                    visible: certCard.changed
                    kind: "danger"
                    text: qsTr("Trust the new one")
                    onClicked: page.asker.answerCertificate(1)
                }
                Item { visible: certCard.changed; width: 8; height: 1 }
                PButton {
                    id: refuseButton
                    kind: certCard.changed ? "primary" : "secondary"
                    text: qsTr("Don't connect")
                    onClicked: page.asker.answerCertificate(0)
                }
                PButton { visible: !certCard.changed; text: qsTr("Only this time"); onClicked: page.asker.answerCertificate(2) }
                PButton {
                    id: trustButton
                    visible: !certCard.changed
                    kind: "primary"
                    text: qsTr("Trust and connect")
                    onClicked: page.asker.answerCertificate(1)
                }
            }
            Keys.onReturnPressed: certCard.changed ? refuseButton.clicked() : trustButton.clicked()
            Keys.onEnterPressed: certCard.changed ? refuseButton.clicked() : trustButton.clicked()
            Keys.onEscapePressed: refuseButton.clicked()
        }
    }

    // The first time a screen is zoomed in past the window: how to move
    // around. Once, for all sessions.
    Settings { id: hints; category: "hints"; property bool zoomPanShown: false }
    Connections {
        target: flick
        function onScrollsChanged() {
            if (flick.scrolls && !hints.zoomPanShown && page.active) {
                hints.zoomPanShown = true
                zoomHint.opacity = 1
                zoomHintTimer.restart()
            }
        }
    }
    Rectangle {
        id: zoomHint
        z: 20
        opacity: 0
        visible: opacity > 0
        anchors.horizontalCenter: flick.horizontalCenter
        anchors.top: flick.top
        anchors.topMargin: 16
        width: Math.min(zoomHintText.implicitWidth + 32, flick.width - 40)
        height: zoomHintText.implicitHeight + 18
        radius: 12
        color: PTheme.toast
        Behavior on opacity { NumberAnimation { duration: 250 } }
        Text {
            font.family: PTheme.fontFamily
            id: zoomHintText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - 32)
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            text: (Prefs.panAtEdges ? qsTr("To move around, rest the pointer near an edge") : qsTr("To move around"))
                  + (Prefs.showOverview ? qsTr(", use the map in the corner") : "")
                  + qsTr(", or press %1 and an arrow key.").arg(PTheme.keys("⌥⌘", "Ctrl+Alt"))
            font.pixelSize: PTheme.fontBody
            color: PTheme.chromeText
        }
        MouseArea { anchors.fill: parent; onClicked: zoomHint.opacity = 0 }
        Timer { id: zoomHintTimer; interval: 7000; onTriggered: zoomHint.opacity = 0 }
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
        color: PTheme.toast
        Behavior on opacity { NumberAnimation { duration: 180 } }
        HoverHandler { id: recordNoticeHover }
        Row {
            id: recordNoticeRow
            anchors.centerIn: parent
            spacing: 12
            Text {
                font.family: PTheme.fontFamily
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, recordNotice.parent.width - 160)
                elide: Text.ElideMiddle
                text: recordNotice.error !== "" ? recordNotice.error
                      : qsTr("Recording saved: %1").arg(recordNotice.path.split("/").pop())
                font.pixelSize: PTheme.fontBody
                color: recordNotice.error !== "" ? PTheme.chromeDanger : "#FFFFFF"
            }
            // Terminal recordings play in Phosphor itself.
            Text {
                font.family: PTheme.fontFamily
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
                font.family: PTheme.fontFamily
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
        color: checked ? Qt.alpha(PTheme.accent, 0.16) : (toolMouse.containsMouse ? PTheme.chromeHover : "transparent")
        PIcon {
            anchors.centerIn: parent
            name: tool.iconName
            size: 19
            color: tool.checked ? PTheme.glow : PTheme.chromeTextSecondary
        }
        Accessible.role: Accessible.Button
        Accessible.name: tip
        Accessible.checkable: checked
        Accessible.onPressAction: tool.clicked()
        Keys.onReturnPressed: tool.clicked()
        Keys.onSpacePressed: tool.clicked()
        FocusRing { shown: tool.activeFocus; gap: 0; cornerRadius: 6 }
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
