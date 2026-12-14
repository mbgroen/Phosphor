import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs
import QtCore
import "Systems.js" as Systems

// Add / edit a connection. General settings plus per-protocol options
// (VNC picture and sign-in options, RDP display/GNOME remote login/devices).
Popup {
    id: editor
    property var conn: ({})
    property bool isNew: true
    property string password: ""
    // Remove the saved password when the connection is saved.
    property bool forgetPassword: false
    // Typing the name of a new group instead of picking one.
    property bool typingGroup: false
    property string groupBeforeTyping: ""
    readonly property bool hasSavedPassword: !isNew && !forgetPassword && Credentials.revision >= 0
                                             && Credentials.hasSavedPassword(conn.id || "")
    signal saved(string connectionId, bool connectNow)
    // Save was pressed without an address: say so next to the field.
    property bool missingAddress: false
    // What the connection looked like when the editor opened, to tell
    // whether Escape or Cancel would throw changes away.
    property string initialState: ""
    readonly property bool dirty: JSON.stringify(conn) !== initialState || password !== "" || forgetPassword

    modal: true
    dim: true
    focus: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(640, parent ? parent.width - 60 : 640)
    height: Math.min(660, parent ? parent.height - 60 : 660)
    padding: 0
    // Escape asks first when something was changed (see tryClose).
    closePolicy: Popup.NoAutoClose

    background: Rectangle {
        radius: 12
        color: PTheme.window
        border.color: PTheme.border
    }

    function edit(connectionId) {
        conn = Store.get(connectionId)
        isNew = false
        password = ""
        forgetPassword = false
        typingGroup = false
        tabs.currentIndex = 0
        missingAddress = false
        initialState = JSON.stringify(conn)
        open()
    }

    function create(proto, prefill) {
        conn = Store.newConnection(proto || "vnc")
        if (prefill) for (const k in prefill) conn[k] = prefill[k]
        isNew = true
        password = ""
        forgetPassword = false
        typingGroup = false
        tabs.currentIndex = 0
        missingAddress = false
        initialState = JSON.stringify(conn)
        open()
    }

    // Helpers to read/write nested option maps
    function opt(group, key) { return (conn[group] || {})[key] }
    function setOpt(group, key, value) {
        const g = Object.assign({}, conn[group] || {})
        g[key] = value
        const c = Object.assign({}, conn)
        c[group] = g
        conn = c
    }
    function set(key, value) {
        const c = Object.assign({}, conn)
        c[key] = value
        conn = c
    }

    // A system's preset depends on the protocol: take the old protocol's
    // preset back out and put the new one's in.
    function setProto(proto) {
        const os = conn.os || "unknown"
        const c = Systems.apply(conn, "unknown")
        c.proto = proto
        conn = Systems.apply(c, os)
    }

    // Escape or Cancel: close, but ask first if that would lose changes.
    function tryClose() {
        if (dirty) discardConfirm.open()
        else close()
    }

    function save(connectNow) {
        if (!conn.host || conn.host.trim() === "") {
            // Show where: the General tab, the field outlined, a line under it.
            missingAddress = true
            tabs.currentIndex = 0
            Qt.callLater(() => (conn.proto === "serial" ? portBox : hostField).forceActiveFocus())
            return
        }
        const id = Store.save(conn)
        if (password !== "") Credentials.setPassword(id, password)
        else if (forgetPassword) Credentials.removePassword(id)
        close()
        saved(id, connectNow)
    }

    PDialog {
        id: discardConfirm
        text: editor.isNew ? qsTr("Discard this new connection?") : qsTr("Discard your changes?")
        informativeText: editor.isNew ? qsTr("It hasn't been saved yet.") : qsTr("The connection keeps the settings it had before.")
        confirmText: qsTr("Discard")
        cancelText: qsTr("Keep Editing")
        destructive: true
        onAccepted: editor.close()
    }

    contentItem: ColumnLayout {
        spacing: 0
        // Return saves and connects (a multi-line field keeps its Return);
        // Escape closes, asking first if something changed.
        Keys.onReturnPressed: editor.save(true)
        Keys.onEnterPressed: editor.save(true)
        Keys.onEscapePressed: editor.tryClose()

        // Title + protocol choice
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 62
            Text {
                font.family: PTheme.fontFamily
                x: 22
                anchors.verticalCenter: parent.verticalCenter
                text: editor.isNew ? qsTr("New connection") : qsTr("Edit connection")
                font.pixelSize: PTheme.fontTitle
                font.weight: Font.Bold
                color: PTheme.text
            }
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 22
                anchors.verticalCenter: parent.verticalCenter
                spacing: 0
                Repeater {
                    model: [{ k: "vnc", t: "VNC" }, { k: "rdp", t: "RDP" }, { k: "ssh", t: "SSH" }, { k: "spice", t: "SPICE" },
                            { k: "serial", t: qsTr("Serial") }]
                    Rectangle {
                        required property var modelData
                        required property int index
                        readonly property bool on: editor.conn.proto === modelData.k
                        width: 64; height: 28
                        radius: 6
                        color: on ? PTheme.accent : PTheme.surfaceRaised
                        border.color: on ? PTheme.accent : PTheme.border
                        Text {
                            font.family: PTheme.fontFamily
                            anchors.centerIn: parent
                            text: modelData.t
                            font.pixelSize: PTheme.fontBody
                            font.weight: Font.DemiBold
                            color: parent.on ? PTheme.onAccent : PTheme.text
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: editor.setProto(modelData.k)
                        }
                    }
                }
            }
        }

        TabBar {
            id: tabs
            Layout.fillWidth: true
            Layout.leftMargin: 22
            Layout.rightMargin: 22
            background: Rectangle { color: "transparent"; Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: PTheme.border } }
            Repeater {
                model: [qsTr("General"),
                        PTheme.isTextProto(editor.conn.proto) ? qsTr("Terminal") : qsTr("Display"),
qsTr("Advanced")]
                TabButton {
                    required property string modelData
                    required property int index
                    text: modelData
                    width: implicitWidth + 24
                    // VoiceOver presses a tab as "toggle" on macOS; the default does nothing.
                    Accessible.onPressAction: tabs.currentIndex = index
                    Accessible.onToggleAction: tabs.currentIndex = index
                    font.pixelSize: PTheme.fontBody
                    contentItem: Text {
                        text: parent.text
                        font: parent.font
                        color: tabs.currentIndex === parent.index ? PTheme.accent : PTheme.textSecondary
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        color: "transparent"
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width; height: 2
                            color: tabs.currentIndex === parent.parent.index ? PTheme.accent : "transparent"
                        }
                    }
                }
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            StackLayout {
                width: parent.width
                currentIndex: tabs.currentIndex

                // ---------- General ----------
                Column {
                    padding: 22
                    spacing: 12
                    width: parent.width
                    FormRow {
                        width: parent.width - 44
                        label: qsTr("Name")
                        PTextField {
                            width: parent.width
                            text: editor.conn.name || ""
                            placeholderText: qsTr("e.g. Office desktop")
                            onTextEdited: editor.set("name", text)
                        }
                    }
                    // Serial: the port and its speed instead of an address
                    FormRow {
                        width: parent.width - 44
                        visible: editor.conn.proto === "serial"
                        label: qsTr("Port")
                        hintColor: editor.missingAddress ? PTheme.danger : PTheme.textTertiary
                        hint: editor.missingAddress ? qsTr("Choose or type the port to save this connection.")
                              : portBox.ports.length === 0
                              ? qsTr("No serial cable found. Plug in the USB serial adapter, then click Refresh, or type the port (COM3, /dev/ttyUSB0).")
                              : qsTr("Phosphor finds this adapter again if it's plugged into another USB socket.")
                        Row {
                            width: parent.width
                            spacing: 8
                            ComboBox {
                                id: portBox
                                property var ports: []
                                function refresh() { ports = SerialPorts.list() }
                                width: parent.width - refreshPorts.width - 8
                                editable: true
                                model: ports
                                textRole: "port"
                                editText: editor.conn.host || ""
                                Component.onCompleted: refresh()
                                onVisibleChanged: if (visible) refresh()
                                delegate: ItemDelegate {
                                    required property var modelData
                                    width: portBox.width
                                    contentItem: Column {
                                        Text { font.family: PTheme.fontFamily; text: modelData.name; color: PTheme.text; font.pixelSize: PTheme.fontBody }
                                        Text { text: modelData.detail; color: PTheme.textTertiary; font.pixelSize: PTheme.fontSmall; font.family: PTheme.monoFamily }
                                    }
                                }
                                onActivated: (i) => {
                                    const p = ports[i]
                                    const c = Object.assign({}, editor.conn)
                                    c.host = p.port
                                    c.serial = Object.assign({}, c.serial || {}, { usbId: p.usbId })
                                    if (!c.name || c.name === editor.conn.host) c.name = p.name
                                    editor.conn = c
                                }
                                onEditTextChanged: if (editText !== (editor.conn.host || "")) {
                                    // Typed by hand: no adapter to follow.
                                    const c = Object.assign({}, editor.conn)
                                    c.host = editText.trim().replace(/^\/dev\//, "")
                                    c.serial = Object.assign({}, c.serial || {}, { usbId: "" })
                                    editor.conn = c
                                }
                            }
                            PButton {
                                id: refreshPorts
                                kind: "secondary"
                                text: qsTr("Refresh")
                                anchors.verticalCenter: portBox.verticalCenter
                                onClicked: portBox.refresh()
                            }
                        }
                    }
                    FormRow {
                        width: parent.width - 44
                        visible: editor.conn.proto === "serial"
                        label: qsTr("Speed")
                        hint: qsTr("Most current equipment, a Raspberry Pi included, uses 115200. Cisco and older network equipment use 9600.")
                        ComboBox {
                            width: 160
                            editable: true
                            model: ["1200", "2400", "4800", "9600", "19200", "38400", "57600", "115200", "230400", "460800", "921600"]
                            editText: String(editor.opt("serial", "baud") || 115200)
                            validator: IntValidator { bottom: 50; top: 4000000 }
                            onEditTextChanged: {
                                const v = parseInt(editText)
                                if (v > 0 && v !== editor.opt("serial", "baud")) editor.setOpt("serial", "baud", v)
                            }
                        }
                    }
                    FormRow {
                        width: parent.width - 44
                        visible: editor.conn.proto !== "serial"
                        label: qsTr("Address")
                        hintColor: editor.missingAddress ? PTheme.danger : PTheme.textTertiary
                        hint: editor.missingAddress ? qsTr("Add an address to save this connection.")
                              : editor.conn.proto === "vnc" ? qsTr("Host name or IP. For VNC display :1 use port 5901.")
                              : editor.conn.proto === "spice" ? qsTr("The computer running the virtual machine, and the SPICE port of its display. For Proxmox, open the console's .vv file instead (Import).")
                              : ""
                        Row {
                            spacing: 8
                            width: parent.width
                            PTextField {
                                id: hostField
                                width: parent.width - 98
                                mono: true
                                text: editor.conn.host || ""
                                placeholderText: "workstation.example.lan"
                                error: editor.missingAddress
                                onTextEdited: { editor.set("host", text.trim()); if (text.trim() !== "") editor.missingAddress = false }
                            }
                            PTextField {
                                width: 90
                                mono: true
                                text: editor.conn.port > 0 ? String(editor.conn.port) : ""
                                placeholderText: String(Store.defaultPort(editor.conn.proto || "vnc"))
                                validator: IntValidator { bottom: 1; top: 65535 }
                                onTextEdited: editor.set("port", parseInt(text) || 0)
                            }
                        }
                    }
                    FormRow {
                        width: parent.width - 44
                        visible: editor.conn.proto !== "spice" && editor.conn.proto !== "serial"
                        label: qsTr("User name")
                        hint: editor.conn.proto === "vnc" ? qsTr("Only needed for servers that sign in with a user account (macOS, VeNCrypt, RealVNC system auth).") : ""
                        PTextField {
                            width: parent.width
                            text: editor.conn.username || ""
                            onTextEdited: editor.set("username", text)
                        }
                    }
                    FormRow {
                        width: parent.width - 44
                        visible: editor.conn.proto === "rdp"
                        label: qsTr("Domain")
                        PTextField {
                            width: parent.width
                            text: editor.conn.domain || ""
                            placeholderText: qsTr("Optional")
                            onTextEdited: editor.set("domain", text)
                        }
                    }
                    FormRow {
                        width: parent.width - 44
                        visible: editor.conn.proto !== "serial"
                        label: qsTr("Password")
                        hint: editor.password !== ""
                              ? (editor.hasSavedPassword ? qsTr("Replaces the saved password when you save.")
                                                         : qsTr("Saved in your %1 when you save, never in Phosphor's files.").arg(Credentials.storeName()))
                              : editor.hasSavedPassword
                              ? qsTr("A password is saved in your %1 and is used to sign in. Type a new one to replace it.").arg(Credentials.storeName())
                              : editor.forgetPassword
                              ? qsTr("The saved password is removed when you save. You'll be asked when you connect.")
                              : qsTr("Leave empty to be asked when you connect.")
                        Row {
                            width: parent.width
                            spacing: 8
                            PTextField {
                                id: passwordField
                                width: parent.width - (forgetButton.visible ? forgetButton.width + 8 : 0)
                                echoMode: TextInput.Password
                                text: editor.password
                                // Dots plus a word, so a saved password doesn't look like an empty field.
                                placeholderText: editor.hasSavedPassword ? "••••••••   " + qsTr("Saved in %1").arg(Credentials.storeName()) : ""
                                onTextEdited: editor.password = text
                            }
                            PButton {
                                id: forgetButton
                                visible: editor.hasSavedPassword && editor.password === ""
                                kind: "secondary"
                                text: qsTr("Forget")
                                anchors.verticalCenter: passwordField.verticalCenter
                                onClicked: editor.forgetPassword = true
                            }
                        }
                    }
                    FormRow {
                        width: parent.width - 44
                        label: qsTr("Group")
                        // Click anywhere on it to pick a group; "New group…"
                        // turns it into a field for the new name.
                        ComboBox {
                            id: groupBox
                            visible: !editor.typingGroup
                            width: parent.width
                            readonly property var names: Store.groups.map(g => g.name)
                            model: [qsTr("No group")].concat(names).concat([qsTr("New group…")])
                            currentIndex: editor.conn.group ? Math.max(0, names.indexOf(editor.conn.group) + 1) : 0
                            onActivated: (index) => {
                                if (index === count - 1) {
                                    editor.groupBeforeTyping = editor.conn.group || ""
                                    editor.typingGroup = true
                                    newGroupField.text = ""
                                    newGroupField.forceActiveFocus()
                                } else {
                                    editor.set("group", index === 0 ? "" : names[index - 1])
                                }
                            }
                        }
                        Row {
                            visible: editor.typingGroup
                            width: parent.width
                            spacing: 8
                            PTextField {
                                id: newGroupField
                                width: parent.width - cancelGroup.width - 8
                                placeholderText: qsTr("Name of the new group")
                                onTextEdited: editor.set("group", text.trim())
                            }
                            PButton {
                                id: cancelGroup
                                kind: "secondary"
                                text: qsTr("Cancel")
                                anchors.verticalCenter: newGroupField.verticalCenter
                                onClicked: {
                                    editor.set("group", editor.groupBeforeTyping)
                                    editor.typingGroup = false
                                }
                            }
                        }
                    }
                    FormRow {
                        width: parent.width - 44
                        visible: editor.conn.proto !== "serial"
                        label: qsTr("System")
                        hint: Systems.tip(editor.conn.os || "unknown", editor.conn.proto || "vnc")
                              || qsTr("Phosphor fills this in when it recognises the computer. Choosing one applies settings that suit it; you can still change them.")
                        ComboBox {
                            width: parent.width
                            textRole: "t"
                            valueRole: "k"
                            model: Systems.list
                            currentIndex: Math.max(0, indexOfValue(editor.conn.os || "unknown"))
                            onActivated: editor.conn = Systems.apply(editor.conn, currentValue)
                        }
                    }
                    FormRow {
                        width: parent.width - 44
                        label: ""
                        PCheck {
                            text: qsTr("Show in Favorites")
                            checked: !!editor.conn.favorite
                            onToggled: editor.set("favorite", checked)
                        }
                    }
                    FormRow {
                        width: parent.width - 44
                        label: qsTr("Notes")
                        ScrollView {
                            width: parent.width
                            height: 80
                            TextArea {
                                text: editor.conn.notes || ""
                                wrapMode: TextEdit.Wrap
                                color: PTheme.text
                                font.pixelSize: PTheme.fontBody
                                onTextChanged: if (text !== (editor.conn.notes || "")) editor.set("notes", text)
                                background: Rectangle { radius: PTheme.radius; color: PTheme.surfaceRaised; border.color: PTheme.border }
                            }
                        }
                    }
                }

                // ---------- Display (with devices) / Terminal ----------
                Column {
                    padding: 22
                    spacing: 12
                    width: parent.width

                    // VNC
                    Column {
                        visible: editor.conn.proto === "vnc"
                        width: parent.width - 44
                        spacing: 12
                        FormRow {
                            label: qsTr("Picture quality")
                            hint: qsTr("Automatic adapts to the network. Low saves bandwidth over slow links.")
                            Choice {
                                group: "vnc"; key: "quality"
                                options: [{ k: "automatic", t: qsTr("Automatic") }, { k: "high", t: qsTr("High (lossless)") },
                                          { k: "medium", t: qsTr("Medium") }, { k: "low", t: qsTr("Low") }]
                            }
                        }
                        FormRow {
                            label: qsTr("Scaling")
                            hint: editor.opt("vnc", "scaling") === "resize"
                                  ? qsTr("Works with servers that allow it, such as TigerVNC and wayvnc (Raspberry Pi OS). It changes the remote screen for everyone watching it. Other servers are scaled to fit: a Mac's Screen Sharing can't be resized this way.")
                                  : ""
                            Choice {
                                group: "vnc"; key: "scaling"
                                options: [{ k: "fit", t: qsTr("Scale to fit window") },
                                          { k: "resize", t: qsTr("Resize the remote screen to the window") },
                                          { k: "actual", t: qsTr("Actual size (scroll)") }]
                            }
                        }
                        FormRow {
                            label: qsTr("Interaction")
                            Column {
                                spacing: 4
                                OptCheck { group: "vnc"; key: "viewOnly"; text: qsTr("View only (don't send mouse and keyboard)") }
                                OptCheck { group: "vnc"; key: "shareSession"; text: qsTr("Share the session with other viewers") }
                                OptCheck { group: "vnc"; key: "clipboard"; text: qsTr("Share clipboard") }
                                OptCheck { group: "vnc"; key: "localCursor"; text: qsTr("Draw the remote cursor locally (smoother)") }
                                OptCheck { group: "vnc"; key: "passShortcuts"; text: qsTr("Pass system keyboard shortcuts to the remote computer") }
                            }
                        }
                    }

                    // RDP
                    Column {
                        visible: editor.conn.proto === "rdp"
                        width: parent.width - 44
                        spacing: 12
                        FormRow {
                            label: qsTr("Resolution")
                            Choice {
                                group: "rdp"; key: "resolution"
                                options: [{ k: "window", t: qsTr("Match window (dynamic)") }, { k: "fullscreen", t: qsTr("Full screen") },
                                          { k: "1920x1080", t: "1920 × 1080" }, { k: "2560x1440", t: "2560 × 1440" }, { k: "1280x800", t: "1280 × 800" }]
                            }
                        }
                        FormRow {
                            label: qsTr("Zoom")
                            // Only while the desktop follows the window: a fixed size is always zoomed as a picture.
                            visible: !/^\d+x\d+$/.test(String(editor.opt("rdp", "resolution") || ""))
                            hint: qsTr("Enlarging the picture works with every server. Windows can also draw everything larger itself, which stays sharp; many Linux servers ignore that.")
                            Choice {
                                group: "rdp"; key: "zoom"
                                options: [{ k: "picture", t: qsTr("Enlarge the picture") },
                                          { k: "remote", t: qsTr("Let the computer draw larger") }]
                            }
                        }
                        FormRow {
                            label: qsTr("Monitors")
                            hint: qsTr("The remote computer gets this many monitors, side by side, each the size of the window. The window shows one at a time; switch in the toolbar.")
                            Choice {
                                group: "rdp"; key: "monitors"
                                options: [{ k: 1, t: qsTr("One") }, { k: 2, t: qsTr("Two") }, { k: 3, t: qsTr("Three") }, { k: 4, t: qsTr("Four") }]
                            }
                        }
                        FormRow {
                            label: qsTr("Display")
                            Column {
                                spacing: 4
                                OptCheck { group: "rdp"; key: "retina"; text: qsTr("Use full Retina / HiDPI resolution") }
                                OptCheck { group: "rdp"; key: "gfx"; text: qsTr("Graphics pipeline (H.264) — needed for GNOME") }
                            }
                        }
                        FormRow {
                            label: qsTr("Sign-in")
                            hint: qsTr("GNOME remote login signs you in to your own desktop session, then hands the connection over to it. Keep NLA and redirection on for that.")
                            Column {
                                spacing: 4
                                width: parent.width
                                Choice {
                                    group: "rdp"; key: "security"
                                    options: [{ k: "negotiate", t: qsTr("Negotiate (recommended)") }, { k: "nla", t: qsTr("NLA (CredSSP)") },
                                              { k: "tls", t: "TLS" }, { k: "rdp", t: qsTr("Legacy RDP security") }]
                                }
                                OptCheck { group: "rdp"; key: "redirection"; text: qsTr("Follow server redirection (GNOME remote login, RDS)") }
                                OptCheck { group: "rdp"; key: "ignoreCert"; text: qsTr("Accept the server's certificate without asking") }
                            }
                        }
                        FormRow {
                            label: qsTr("Devices")
                            Column {
                                spacing: 4
                                OptCheck { group: "rdp"; key: "clipboard"; text: qsTr("Share clipboard") }
                                OptCheck { group: "rdp"; key: "audio"; text: qsTr("Play remote sound on this computer") }
                                OptCheck { group: "rdp"; key: "microphone"; text: qsTr("Use this computer's microphone") }
                                OptCheck { group: "rdp"; key: "printers"; text: qsTr("Share this computer's printers") }
                            }
                        }
                        FormRow {
                            label: qsTr("Shared folder")
                            hint: qsTr("A local folder the remote computer can open as a drive.")
                            Row {
                                spacing: 8
                                width: parent.width
                                PTextField {
                                    width: parent.width - rdpFolderButton.width - 8
                                    mono: true
                                    text: editor.opt("rdp", "sharedFolder") || ""
                                    placeholderText: qsTr("None")
                                    onTextEdited: editor.setOpt("rdp", "sharedFolder", text.trim())
                                }
                                PButton {
                                    id: rdpFolderButton
                                    text: qsTr("Choose…")
                                    onClicked: rdpFolderDialog.open()
                                }
                            }
                            FolderDialog {
                                id: rdpFolderDialog
                                title: qsTr("Folder to share with the remote computer")
                                onAccepted: {
                                    let path = decodeURIComponent(selectedFolder.toString().replace(/^file:\/\//, ""))
                                    if (/^\/[A-Za-z]:\//.test(path)) path = path.substring(1) // Windows: /C:/…
                                    editor.setOpt("rdp", "sharedFolder", path)
                                }
                            }
                        }
                    }

                    // SPICE
                    Column {
                        visible: editor.conn.proto === "spice"
                        width: parent.width - 44
                        spacing: 12
                        FormRow {
                            label: qsTr("Screen size")
                            hint: qsTr("Needs the SPICE guest agent in the virtual machine (spice-vdagent on Linux, the SPICE guest tools on Windows). Without it the picture is scaled instead.")
                            OptCheck { group: "spice"; key: "resize"; text: qsTr("Make the virtual machine's screen match the window") }
                        }
                        FormRow {
                            label: qsTr("Interaction")
                            Column {
                                spacing: 4
                                OptCheck { group: "spice"; key: "viewOnly"; text: qsTr("View only (don't send mouse and keyboard)") }
                                OptCheck { group: "spice"; key: "clipboard"; text: qsTr("Share clipboard (needs the guest agent)") }
                            }
                        }
                        FormRow {
                            label: qsTr("Devices")
                            Column {
                                spacing: 4
                                OptCheck { group: "spice"; key: "audio"; text: qsTr("Play the virtual machine's sound on this computer") }
                                OptCheck { group: "spice"; key: "microphone"; text: qsTr("Use this computer's microphone") }
                            }
                        }
                        FormRow {
                            label: qsTr("Monitors")
                            hint: qsTr("The virtual machine needs as many displays (heads) and the SPICE guest agent. The window shows one monitor at a time; switch in the toolbar.")
                            Choice {
                                group: "spice"; key: "monitors"
                                options: [{ k: 1, t: qsTr("One") }, { k: 2, t: qsTr("Two") }, { k: 3, t: qsTr("Three") }, { k: 4, t: qsTr("Four") }]
                            }
                        }
                        FormRow {
                            label: qsTr("Shared folder")
                            hint: qsTr("A folder on this computer the virtual machine can open. Needs spice-webdavd in the virtual machine (part of the Windows guest tools).")
                            Column {
                                spacing: 6
                                width: parent.width
                                Row {
                                    spacing: 8
                                    width: parent.width
                                    PTextField {
                                        id: spiceFolder
                                        width: parent.width - spiceFolderButton.width - 8
                                        mono: true
                                        text: editor.opt("spice", "sharedFolder") || ""
                                        placeholderText: qsTr("None")
                                        onTextEdited: editor.setOpt("spice", "sharedFolder", text.trim())
                                    }
                                    PButton {
                                        id: spiceFolderButton
                                        text: qsTr("Choose…")
                                        onClicked: spiceFolderDialog.open()
                                    }
                                }
                                OptCheck {
                                    visible: !!editor.opt("spice", "sharedFolder")
                                    group: "spice"; key: "sharedReadOnly"; text: qsTr("Read only")
                                }
                            }
                            FolderDialog {
                                id: spiceFolderDialog
                                title: qsTr("Folder to share with the virtual machine")
                                onAccepted: {
                                    let path = decodeURIComponent(selectedFolder.toString().replace(/^file:\/\//, ""))
                                    if (/^\/[A-Za-z]:\//.test(path)) path = path.substring(1) // Windows: /C:/…
                                    editor.setOpt("spice", "sharedFolder", path)
                                }
                            }
                        }
                    }

                    // SSH
                    Column {
                        visible: PTheme.isTextProto(editor.conn.proto)
                        width: parent.width - 44
                        spacing: 12
                        FormRow {
                            label: qsTr("Font size")
                            SpinBox {
                                from: 9; to: 28
                                value: editor.opt("ssh", "fontSize") || 13
                                onValueModified: editor.setOpt("ssh", "fontSize", value)
                            }
                        }
                        FormRow {
                            label: qsTr("Keyboard")
                            visible: Qt.platform.os === "osx"
                            OptCheck { group: "ssh"; key: "optionAsMeta"; text: qsTr("Use Option as Meta key (for Emacs and shell shortcuts)") }
                        }
                    }
                }

                // ---------- Advanced ----------
                Column {
                    padding: 22
                    spacing: 12
                    width: parent.width

                    FormRow {
                        id: viaRow
                        width: parent.width - 44
                        visible: editor.conn.proto !== "serial"
                        label: qsTr("Connect through")
                        // Saved SSH connections, except this one.
                        readonly property var jumps: Store.listOf("ssh").filter(j => j.id !== editor.conn.id)
                        readonly property var options: [{ k: "", t: qsTr("Directly") }].concat(
                            jumps.map(j => ({ k: j.id, t: j.name && j.name !== j.host ? j.name + " (" + j.host + ")" : j.host })))
                        hint: editor.conn.via
                              ? qsTr("Phosphor signs in to that computer with SSH first, and reaches this one from there.")
                              : jumps.length === 0
                              ? qsTr("To reach a computer that's only reachable from another one (a jump host), save an SSH connection to that one first.")
                              : qsTr("For a computer that's only reachable from another one (a jump host).")
                        ComboBox {
                            width: Math.min(320, parent ? parent.width : 320)
                            model: viaRow.options
                            textRole: "t"
                            valueRole: "k"
                            enabled: viaRow.jumps.length > 0 || !!editor.conn.via
                            currentIndex: Math.max(0, indexOfValue(editor.conn.via || ""))
                            onActivated: editor.set("via", currentValue)
                        }
                    }

                    Column {
                        visible: editor.conn.proto === "vnc"
                        width: parent.width - 44
                        spacing: 12
                        FormRow {
                            label: qsTr("Sign-in method")
                            hint: editor.opt("vnc", "auth") === "automatic" || !editor.opt("vnc", "auth")
                                  ? qsTr("Phosphor uses the safest method the server offers. Choose one only if a server needs it.")
                                  : editor.opt("vnc", "auth") === "vncpassword"
                                  ? qsTr("Classic VNC password: only the first 8 characters count, and the session isn't encrypted.")
                                  : editor.opt("vnc", "auth") === "none"
                                  ? qsTr("No sign-in. Only for servers on a network you trust.")
                                  : ""
                            Choice {
                                group: "vnc"; key: "auth"
                                options: [{ k: "automatic", t: qsTr("Automatic") },
                                          { k: "rsaaes", t: qsTr("RSA-AES (RealVNC Server, wayvnc)") },
                                          { k: "vencrypt", t: qsTr("VeNCrypt (TLS)") },
                                          { k: "vncpassword", t: qsTr("VNC password") },
                                          { k: "ard", t: qsTr("Apple (macOS Screen Sharing)") },
                                          { k: "mslogon", t: qsTr("UltraVNC MS-Logon") },
                                          { k: "none", t: qsTr("None") }]
                            }
                        }
                        FormRow {
                            label: qsTr("Encodings")
                            hint: qsTr("Advanced: space-separated preference list, e.g. “tight zrle hextile raw”. Empty uses the picture-quality preset.")
                            PTextField {
                                width: parent.width
                                mono: true
                                text: editor.opt("vnc", "encodings") || ""
                                placeholderText: qsTr("From picture quality")
                                onTextEdited: editor.setOpt("vnc", "encodings", text)
                            }
                        }
                        FormRow {
                            label: qsTr("Compression")
                            hint: qsTr("0 = fastest, 9 = smallest. Automatic follows the picture quality.")
                            Row {
                                spacing: 10
                                Slider {
                                    id: compress
                                    width: 220
                                    from: -1; to: 9; stepSize: 1
                                    value: editor.opt("vnc", "compressLevel") ?? -1
                                    onMoved: editor.setOpt("vnc", "compressLevel", value)
                                }
                                Text {
                                    font.family: PTheme.fontFamily
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: compress.value < 0 ? qsTr("Automatic") : compress.value
                                    font.pixelSize: PTheme.fontBody
                                    color: PTheme.text
                                }
                            }
                        }
                    }

                    Column {
                        visible: editor.conn.proto === "rdp"
                        width: parent.width - 44
                        spacing: 12
                        FormRow {
                            label: qsTr("RD Gateway")
                            PTextField {
                                width: parent.width
                                mono: true
                                text: editor.opt("rdp", "gateway") || ""
                                placeholderText: qsTr("None")
                                onTextEdited: editor.setOpt("rdp", "gateway", text)
                            }
                        }
                        FormRow {
                            label: qsTr("Gateway user")
                            PTextField {
                                width: parent.width
                                text: editor.opt("rdp", "gatewayUser") || ""
                                placeholderText: qsTr("Same as connection")
                                onTextEdited: editor.setOpt("rdp", "gatewayUser", text)
                            }
                        }
                    }

                    Column {
                        visible: editor.conn.proto === "spice"
                        width: parent.width - 44
                        spacing: 12
                        FormRow {
                            label: qsTr("TLS port")
                            hint: qsTr("For a display that encrypts with TLS (QEMU's tls-port). A certificate this computer doesn't know is shown to you to check the first time.")
                            PTextField {
                                width: 90
                                mono: true
                                text: editor.opt("spice", "tlsPort") > 0 ? String(editor.opt("spice", "tlsPort")) : ""
                                placeholderText: qsTr("None")
                                validator: IntValidator { bottom: 1; top: 65535 }
                                onTextEdited: editor.setOpt("spice", "tlsPort", parseInt(text) || 0)
                            }
                        }
                        FormRow {
                            label: qsTr("Proxy")
                            hint: qsTr("An HTTP proxy to reach the display through, such as http://proxmox.lan:3128.")
                            PTextField {
                                width: parent.width
                                mono: true
                                text: editor.opt("spice", "proxy") || ""
                                placeholderText: qsTr("None")
                                onTextEdited: editor.setOpt("spice", "proxy", text.trim())
                            }
                        }
                    }

                    // Serial line settings
                    Column {
                        visible: editor.conn.proto === "serial"
                        width: parent.width - 44
                        spacing: 12
                        Text {
                            font.family: PTheme.fontFamily
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: qsTr("Almost all equipment uses 8 data bits, no parity and 1 stop bit (8N1). Change these only if its manual says so.")
                            color: PTheme.textSecondary
                            font.pixelSize: PTheme.fontBody
                        }
                        FormRow {
                            label: qsTr("Data bits")
                            Choice {
                                group: "serial"; key: "dataBits"
                                options: [{ k: 8, t: "8" }, { k: 7, t: "7" }, { k: 6, t: "6" }, { k: 5, t: "5" }]
                            }
                        }
                        FormRow {
                            label: qsTr("Parity")
                            Choice {
                                group: "serial"; key: "parity"
                                options: [{ k: "none", t: qsTr("None") }, { k: "even", t: qsTr("Even") }, { k: "odd", t: qsTr("Odd") },
                                          { k: "mark", t: qsTr("Mark") }, { k: "space", t: qsTr("Space") }]
                            }
                        }
                        FormRow {
                            label: qsTr("Stop bits")
                            Choice {
                                group: "serial"; key: "stopBits"
                                options: [{ k: 1, t: "1" }, { k: 2, t: "2" }]
                            }
                        }
                        FormRow {
                            label: qsTr("Flow control")
                            Choice {
                                group: "serial"; key: "flow"
                                options: [{ k: "none", t: qsTr("None") }, { k: "hardware", t: qsTr("Hardware (RTS/CTS)") },
                                          { k: "software", t: qsTr("Software (XON/XOFF)") }]
                            }
                        }
                        FormRow {
                            label: ""
                            OptCheck { group: "serial"; key: "wake"; text: qsTr("Press Return after connecting, so a prompt appears") }
                        }
                    }

                    Column {
                        visible: editor.conn.proto === "ssh"
                        width: parent.width - 44
                        spacing: 12
                        FormRow {
                            id: keyRow
                            label: qsTr("Private key")
                            // The keys in ~/.ssh, found when the editor opens or a key is picked.
                            property var keys: []
                            property string error: ""
                            readonly property string current: editor.opt("ssh", "identityFile") || ""
                            readonly property var currentKey: {
                                for (const k of keys) if (k.path === current) return k
                                return current ? SshKeys.inspect(current) : null
                            }
                            function refresh() { keys = SshKeys.list() }
                            function pick(path) {
                                error = ""
                                editor.setOpt("ssh", "identityFile", path)
                                refresh()
                            }
                            Component.onCompleted: refresh()
                            Connections {
                                target: editor
                                function onVisibleChanged() { if (editor.visible) keyRow.refresh() }
                            }

                            hintColor: error || (currentKey && !currentKey.ok) ? PTheme.danger : PTheme.textTertiary
                            hint: {
                                if (error) return error
                                if (!current) return qsTr("Phosphor uses ssh-agent and your usual keys in ~/.ssh, the same as the ssh command.")
                                const k = currentKey
                                if (!k || !k.ok) return k && k.error ? k.error : ""
                                const parts = [qsTr("%1 key").arg(k.type || qsTr("SSH")) + " · " + k.path]
                                if (k.comment) parts.push(k.comment)
                                parts.push(k.encrypted ? qsTr("asks for its passphrase") : qsTr("no passphrase"))
                                return parts.join(" · ")
                            }

                            ComboBox {
                                id: keyChoice
                                width: Math.min(320, parent ? parent.width : 320)
                                textRole: "t"
                                valueRole: "k"
                                model: {
                                    const m = [{ k: "", t: qsTr("Automatic") }]
                                    let found = false
                                    for (const key of keyRow.keys) {
                                        m.push({ k: key.path, t: key.name + (key.type ? "  (" + key.type + ")" : "") })
                                        if (key.path === keyRow.current) found = true
                                    }
                                    if (keyRow.current && !found)
                                        m.push({ k: keyRow.current, t: keyRow.current.split(/[\\/]/).pop() })
                                    m.push({ k: "\u0001other", t: qsTr("Other key…") })
                                    return m
                                }
                                currentIndex: Math.max(0, indexOfValue(keyRow.current))
                                onActivated: {
                                    if (currentValue === "\u0001other") {
                                        currentIndex = Qt.binding(() => Math.max(0, indexOfValue(keyRow.current)))
                                        keyDialog.open()
                                    } else {
                                        keyRow.pick(currentValue)
                                    }
                                }
                            }
                            FileDialog {
                                id: keyDialog
                                title: qsTr("Choose your SSH private key")
                                currentFolder: StandardPaths.writableLocation(StandardPaths.HomeLocation) + "/.ssh"
                                onAccepted: {
                                    const r = SshKeys.inspect(selectedFile.toString())
                                    if (r.ok) keyRow.pick(r.path)
                                    else keyRow.error = r.error
                                }
                            }
                        }
                        FormRow {
                            label: ""
                            Column {
                                spacing: 4
                                OptCheck { group: "ssh"; key: "agent"; text: qsTr("Use ssh-agent") }
                                OptCheck { group: "ssh"; key: "sshConfig"; text: qsTr("Read ~/.ssh/config") }
                            }
                        }
                    }

                }
            }
        }

        // Footer
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 58
            color: PTheme.surface
            radius: 12
            Rectangle { width: parent.width; height: 1; color: PTheme.border }
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                PButton { text: qsTr("Cancel"); onClicked: editor.tryClose() }
                PButton { text: qsTr("Save"); onClicked: editor.save(false) }
                PButton { kind: "primary"; text: qsTr("Save and connect"); onClicked: editor.save(true) }
            }
        }
    }

    component PCheck: CheckBox {
        id: cb
        font.pixelSize: PTheme.fontBody
        padding: 2
        contentItem: Text {
            text: cb.text
            font: cb.font
            color: PTheme.text
            leftPadding: cb.indicator.width + 6
            verticalAlignment: Text.AlignVCenter
        }
    }

    component OptCheck: PCheck {
        property string group
        property string key
        checked: !!editor.opt(group, key)
        onToggled: editor.setOpt(group, key, checked)
    }

    component Choice: ComboBox {
        property string group
        property string key
        property var options: []
        width: Math.min(320, parent ? parent.width : 320)
        model: options
        textRole: "t"
        valueRole: "k"
        currentIndex: Math.max(0, indexOfValue(editor.opt(group, key)))
        onActivated: editor.setOpt(group, key, currentValue)
    }
}
