import QtQuick
import QtQuick.Controls.Basic
import Phosphor.Core

// A live remote session: toolbar on top, remote screen below, and overlays
// for connecting, signing in and errors.
Rectangle {
    id: page
    property Session session
    signal closed()
    signal toggleFullScreen()
    signal toggleSidebar()
    property bool sidebarShown: true
    property bool fullScreen: false
    color: "#08090A"

    readonly property string status: session ? session.status : ""
    readonly property bool isTerminal: session !== null && session.proto === "ssh"
    property bool filesShown: false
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

        ToolIcon {
            id: sidebarToggle
            x: 8
            anchors.verticalCenter: parent.verticalCenter
            iconName: "sidebar"
            tip: page.sidebarShown ? qsTr("Hide sidebar") : qsTr("Show sidebar")
            onClicked: page.toggleSidebar()
        }
        Rectangle {
            id: stateDot
            anchors.left: sidebarToggle.right
            anchors.leftMargin: 10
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
            spacing: 2
            ToolIcon {
                visible: !page.isTerminal
                iconName: "fit"
                tip: page.session && page.session.scaleToFit ? qsTr("Show at actual size") : qsTr("Scale to fit window")
                checked: page.session && page.session.scaleToFit
                enabled: page.status === "connected"
                onClicked: page.session.scaleToFit = !page.session.scaleToFit
            }
            ToolIcon {
                iconName: "eye"
                tip: page.session && page.session.viewOnly ? qsTr("View only: on (click to control)") : qsTr("View only: off")
                checked: page.session && page.session.viewOnly
                enabled: page.status === "connected"
                onClicked: page.session.viewOnly = !page.session.viewOnly
            }
            ToolIcon {
                visible: page.isTerminal
                iconName: "folder"
                tip: page.filesShown ? qsTr("Hide files") : qsTr("Files on this server (SFTP)")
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
                iconName: "keyboard"
                tip: qsTr("Send Ctrl+Alt+Del")
                enabled: page.status === "connected"
                onClicked: page.session.sendCtrlAltDel()
            }
            ToolIcon {
                iconName: page.fullScreen ? "collapse" : "expand"
                tip: page.fullScreen ? qsTr("Exit full screen") : qsTr("Full screen")
                onClicked: page.toggleFullScreen()
            }
            Rectangle { width: 1; height: 20; color: "#26302F"; anchors.verticalCenter: parent.verticalCenter }
            Rectangle {
                width: discRow.implicitWidth + 20; height: 28
                radius: 14
                anchors.verticalCenter: parent.verticalCenter
                color: discMouse.containsMouse ? Qt.alpha(PTheme.danger, 0.22) : "transparent"
                border.color: Qt.alpha(PTheme.danger, 0.5)
                Row {
                    id: discRow
                    anchors.centerIn: parent
                    spacing: 5
                    PIcon { name: "close"; size: 13; color: "#FF8A80"; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Disconnect"); font.pixelSize: PTheme.fontBody; color: "#FF8A80"; anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea { id: discMouse; anchors.fill: parent; hoverEnabled: true; onClicked: page.closed() }
            }
        }
    }

    // Remote screen
    Flickable {
        id: flick
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        interactive: false // the remote screen gets the mouse; use scrollbars or the wheel outside
        visible: page.status === "connected" && !page.isTerminal
        readonly property bool fit: page.session ? page.session.scaleToFit : true
        contentWidth: fit ? width : Math.max(width, view.width)
        contentHeight: fit ? height : Math.max(height, view.height)
        ScrollBar.vertical: ScrollBar { policy: flick.fit ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded }
        ScrollBar.horizontal: ScrollBar { policy: flick.fit ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded }

        RemoteView {
            id: view
            session: page.session
            focus: true
            width: flick.fit ? flick.width : contentWidth / Screen.devicePixelRatio
            height: flick.fit ? flick.height : contentHeight / Screen.devicePixelRatio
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

        // Scrollback position
        Rectangle {
            visible: term.scroll > 0
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 10
            width: scrollText.implicitWidth + 20; height: 26; radius: 13
            color: Qt.rgba(0.17, 0.83, 0.64, 0.16)
            border.color: Qt.rgba(0.17, 0.83, 0.64, 0.5)
            Text {
                id: scrollText
                anchors.centerIn: parent
                text: qsTr("%1 lines up · click to return").arg(term.scroll)
                font.pixelSize: PTheme.fontSmall + 1
                color: "#2BD3A2"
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
        visible: page.isTerminal && page.filesShown && page.keepTerminal
        files: page.isTerminal && page.session ? page.session.files : null
        onCloseRequested: { page.filesShown = false; term.forceActiveFocus() }
        onFocusTerminal: term.forceActiveFocus()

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
        if (filesShown) filesPanel.show()
        else term.forceActiveFocus()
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

    onStatusChanged: if (status === "connected") (isTerminal ? term : view).forceActiveFocus()

    // Connecting / failed / unsupported overlay
    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: header.height / 2
        spacing: 14
        width: Math.min(460, parent.width - 40)
        visible: page.status !== "connected" && page.status !== "authenticating" && !page.keepTerminal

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
        visible: page.status === "authenticating" && page.session && page.session.prompt === "credentials"
        anchors.centerIn: parent
        width: 360
        height: authColumn.implicitHeight + 40
        radius: 12
        color: PTheme.surfaceRaised
        border.color: PTheme.border
        onVisibleChanged: if (visible) {
            pw.text = ""
            if (userField.text === "" && page.session) {
                const c = page.session.connection
                userField.text = c && c.username ? ((c.domain ? c.domain + "\\" : "") + c.username) : ""
            }
            (userField.visible && userField.text === "" ? userField : pw).forceActiveFocus()
        }

        Column {
            id: authColumn
            anchors.fill: parent
            anchors.margins: 20
            spacing: 10
            Text {
                text: !page.session ? ""
                      : page.session.askKind === "passphrase" ? qsTr("Unlock your key")
                      : page.session.askKind === "answer" ? qsTr("%1 asks a question").arg(page.session.name)
                      : qsTr("Sign in to %1").arg(page.session.name)
                font.pixelSize: PTheme.fontLarge
                font.weight: Font.Bold
                color: PTheme.text
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: !page.session ? ""
                      : page.isTerminal ? page.session.message
                      : page.session.proto === "rdp"
                        ? (page.session.message.indexOf("not accepted") >= 0
                           ? page.session.message
                           : qsTr("Use your account on that computer. For a domain, type DOMAIN\\user."))
                      : page.session.needsUsername ? qsTr("The server asks for a user name and password.")
                      : qsTr("The server asks for its VNC password.")
                color: page.session && page.session.message.indexOf("not accepted") >= 0 ? PTheme.danger : PTheme.textSecondary
                font.pixelSize: PTheme.fontBody
            }
            PTextField {
                id: userField
                width: parent.width
                visible: page.session && page.session.needsUsername
                placeholderText: qsTr("User name")
                onAccepted: pw.forceActiveFocus()
            }
            PTextField {
                id: pw
                width: parent.width
                echoMode: TextInput.Password
                placeholderText: !page.session ? "" : page.session.askKind === "passphrase" ? qsTr("Passphrase")
                                 : page.session.askKind === "answer" ? qsTr("Answer") : qsTr("Password")
                onAccepted: page.submitCredentials()
            }
            CheckBox {
                id: remember
                visible: !page.session || page.session.askKind === "password"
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
                PButton { text: qsTr("Cancel"); onClicked: page.session.cancelCredentials() }
                PButton {
                    kind: "primary"
                    text: page.session && page.session.askKind === "passphrase" ? qsTr("Unlock") : qsTr("Sign in")
                    onClicked: page.submitCredentials()
                }
            }
        }
    }

    // Certificate check (RDP): who is this server?
    Rectangle {
        id: certCard
        visible: page.status === "authenticating" && page.session && page.session.prompt === "certificate"
        readonly property var cert: page.session ? page.session.certificate : ({})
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
                PButton { text: qsTr("Don't connect"); onClicked: page.session.answerCertificate(0) }
                PButton { text: qsTr("Only this time"); onClicked: page.session.answerCertificate(2) }
                PButton {
                    kind: "primary"
                    text: certCard.changed ? qsTr("Trust the new one") : qsTr("Trust and connect")
                    onClicked: page.session.answerCertificate(1)
                }
            }
        }
    }

    function submitCredentials() {
        session.provideCredentials(userField.text, pw.text, remember.checked)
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
            color: tool.checked ? "#2BD3A2" : "#A7B4B0"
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
