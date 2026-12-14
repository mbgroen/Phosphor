import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtCore

// Export connections to a .phr file: tick groups and connections, and
// optionally include their saved passwords, protected with a password.
Popup {
    id: sheet
    signal finished(string message)
    signal failed(string message)

    // [{kind: "group", name, ids} | {kind: "conn", id, name, proto, host, indent}]
    property var rows: []
    property var selected: ({})
    property int rev: 0          // bumps on every selection change, for bindings
    property bool advanced: false
    property bool withPasswords: false

    readonly property var chosenIds: { rev; return Object.keys(selected).filter(k => selected[k]) }
    // Jump hosts the chosen connections go through come along.
    readonly property var allIds: chosenIds.length ? Transfer.withJumpHosts(chosenIds) : []
    readonly property var addedNames: {
        const out = []
        for (const id of allIds) if (!selected[id]) out.push(Store.get(id).name)
        return out
    }
    readonly property int passwordCount: allIds.length ? Transfer.savedPasswordCount(allIds) : 0
    readonly property int minLength: Transfer.minPasswordLength()
    readonly property int strength: Transfer.passwordStrength(pass1.text)
    property bool showPasswords: false
    readonly property bool passwordsReady: !withPasswords
                                           || (pass1.text.length >= minLength && pass1.text === pass2.text)

    modal: true
    dim: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(560, parent ? parent.width - 60 : 560)
    height: Math.min(640, parent ? parent.height - 60 : 640)
    padding: 0
    closePolicy: Popup.CloseOnEscape
    background: Rectangle { radius: PTheme.radiusLarge; color: PTheme.window; border.color: PTheme.border }

    // Opens with `ids` ticked (all connections when empty).
    function start(ids) {
        const all = Store.summary()
        const hasGroups = all.some(c => c.group !== "")
        const out = []
        let current = null
        for (const c of all) {
            if (hasGroups && (current === null || current.name !== c.group)) {
                current = { kind: "group", name: c.group, ids: [] }
                out.push(current)
            }
            if (current) current.ids.push(c.id)
            out.push({ kind: "conn", id: c.id, name: c.name, proto: c.proto, host: c.host, indent: hasGroups })
        }
        rows = out
        const sel = {}
        for (const c of all) sel[c.id] = !ids || ids.length === 0 || ids.indexOf(c.id) >= 0
        selected = sel
        rev++
        advanced = false
        withPasswords = false
        pass1.text = ""
        pass2.text = ""
        showPasswords = false
        list.positionViewAtBeginning()
        open()
    }

    function setIds(ids, on) {
        const sel = selected
        for (const id of ids) sel[id] = on
        selected = sel
        rev++
    }

    contentItem: Item {
        // Header
        Column {
            id: header
            x: 22; y: 18
            width: parent.width - 44
            spacing: 4
            Text {
                font.family: PTheme.fontFamily
                text: qsTr("Export connections")
                font.pixelSize: PTheme.fontTitle
                font.weight: Font.Bold
                color: PTheme.text
            }
            Text {
                font.family: PTheme.fontFamily
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("Choose what goes in the file. Open it in Phosphor on another computer to add these connections there.")
                font.pixelSize: PTheme.fontBody
                color: PTheme.textSecondary
            }
            Row {
                topPadding: 6
                spacing: 14
                PButton { kind: "link"; text: qsTr("Select all"); onClicked: sheet.setIds(sheet.rows.filter(r => r.kind === "conn").map(r => r.id), true) }
                PButton { kind: "link"; text: qsTr("Select none"); onClicked: sheet.setIds(sheet.rows.filter(r => r.kind === "conn").map(r => r.id), false) }
            }
        }

        // Groups and connections
        Rectangle {
            id: listBox
            x: 22
            anchors.top: header.bottom
            anchors.topMargin: 10
            anchors.bottom: below.top
            anchors.bottomMargin: 12
            width: parent.width - 44
            radius: PTheme.radius
            color: PTheme.card
            border.color: PTheme.border
            clip: true
            ListView {
                id: list
                anchors.fill: parent
                anchors.margins: 1
                model: sheet.rows
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    readonly property bool isGroup: modelData.kind === "group"
                    readonly property int ticked: {
                        sheet.rev
                        if (!isGroup) return sheet.selected[modelData.id] ? 2 : 0
                        const n = modelData.ids.filter(id => sheet.selected[id]).length
                        return n === 0 ? 0 : (n === modelData.ids.length ? 2 : 1)
                    }
                    width: ListView.view.width
                    height: isGroup ? 36 : 32
                    color: rowMouse.containsMouse ? PTheme.rowHover : "transparent"
                    TickBox {
                        x: row.isGroup || !row.modelData.indent ? 12 : 38
                        anchors.verticalCenter: parent.verticalCenter
                        checked: row.ticked === 2
                        partial: row.ticked === 1
                    }
                    Row {
                        x: (row.isGroup || !row.modelData.indent ? 12 : 38) + 28
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - x - 12
                        spacing: 8
                        PIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: row.isGroup ? "folder" : PTheme.protoIcon(row.modelData.proto)
                            size: 15
                            color: row.isGroup ? PTheme.textSecondary : PTheme.protoColor(row.modelData.proto)
                        }
                        Text {
                            font.family: PTheme.fontFamily
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.isGroup ? (row.modelData.name || qsTr("No group")) : row.modelData.name
                            font.pixelSize: PTheme.fontBody
                            font.weight: row.isGroup ? Font.DemiBold : Font.Normal
                            color: PTheme.text
                            elide: Text.ElideRight
                            width: Math.min(implicitWidth, parent.width * 0.55)
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.isGroup ? row.modelData.ids.length : row.modelData.host
                            font.pixelSize: PTheme.fontSmall + 1
                            font.family: PTheme.monoFamily
                            color: PTheme.textTertiary
                            elide: Text.ElideRight
                            width: Math.min(implicitWidth, parent.width * 0.4)
                        }
                    }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: row.toggle()
                    }
                    function toggle() {
                        sheet.setIds(row.isGroup ? row.modelData.ids : [row.modelData.id], row.ticked !== 2)
                    }
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: row.isGroup ? (row.modelData.name || qsTr("No group")) : row.modelData.name
                    Accessible.checked: row.ticked === 2
                    Accessible.onPressAction: toggle()
                    Accessible.onToggleAction: toggle()
                }
            }
        }

        // Jump hosts, passwords and the buttons
        Column {
            id: below
            x: 22
            width: parent.width - 44
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16
            spacing: 10

            Text {
                font.family: PTheme.fontFamily
                visible: sheet.addedNames.length > 0
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("Also included, as a jump host: %1.").arg(sheet.addedNames.join(", "))
                font.pixelSize: PTheme.fontSmall + 1
                color: PTheme.textSecondary
            }

            // Advanced: passwords
            PButton {
                kind: "link"
                text: (sheet.advanced ? "▾ " : "▸ ") + qsTr("Advanced")
                onClicked: sheet.advanced = !sheet.advanced
            }
            Column {
                visible: sheet.advanced
                width: parent.width
                spacing: 8
                Item {
                    width: parent.width
                    height: 22
                    opacity: sheet.passwordCount > 0 ? 1 : 0.5
                    TickBox {
                        anchors.verticalCenter: parent.verticalCenter
                        checked: sheet.withPasswords && sheet.passwordCount > 0
                    }
                    Text {
                        font.family: PTheme.fontFamily
                        x: 28
                        anchors.verticalCenter: parent.verticalCenter
                        text: sheet.passwordCount > 0
                              ? qsTr("Include saved passwords (%1)").arg(sheet.passwordCount)
                              : qsTr("Include saved passwords (none saved for these)")
                        font.pixelSize: PTheme.fontBody
                        color: PTheme.text
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: sheet.passwordCount > 0
                        cursorShape: Qt.PointingHandCursor
                        onClicked: sheet.withPasswords = !sheet.withPasswords
                    }
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: qsTr("Include saved passwords")
                    Accessible.checked: sheet.withPasswords
                    Accessible.onPressAction: if (sheet.passwordCount > 0) sheet.withPasswords = !sheet.withPasswords
                    Accessible.onToggleAction: if (sheet.passwordCount > 0) sheet.withPasswords = !sheet.withPasswords
                }
                Column {
                    visible: sheet.withPasswords && sheet.passwordCount > 0
                    width: parent.width
                    spacing: 6
                    Text {
                        font.family: PTheme.fontFamily
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: qsTr("The passwords are encrypted with a password you choose here. Whoever imports the file needs it, so send it to them separately, not with the file. Without it, the connections are added without passwords.")
                        font.pixelSize: PTheme.fontSmall + 1
                        color: PTheme.textSecondary
                    }
                    Row {
                        width: parent.width
                        spacing: 8
                        PTextField {
                            id: pass1
                            width: (parent.width - 8) / 2
                            echoMode: sheet.showPasswords ? TextInput.Normal : TextInput.Password
                            mono: sheet.showPasswords
                            placeholderText: qsTr("Password for this file")
                        }
                        PTextField {
                            id: pass2
                            width: (parent.width - 8) / 2
                            echoMode: sheet.showPasswords ? TextInput.Normal : TextInput.Password
                            mono: sheet.showPasswords
                            placeholderText: qsTr("Repeat it")
                        }
                    }
                    // How strong: three bars and a word, under the first field
                    Row {
                        visible: pass1.text.length > 0
                        spacing: 8
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 3
                            Repeater {
                                model: 3
                                Rectangle {
                                    required property int index
                                    width: 28; height: 4; radius: 2
                                    color: index < sheet.strength
                                           ? (sheet.strength === 1 ? PTheme.warning : sheet.strength === 2 ? PTheme.accent : PTheme.success)
                                           : PTheme.border
                                }
                            }
                        }
                        Text {
                            font.family: PTheme.fontFamily
                            anchors.verticalCenter: parent.verticalCenter
                            text: sheet.strength === 0 ? qsTr("Too short: use at least %1 characters.").arg(sheet.minLength)
                                : sheet.strength === 1 ? qsTr("Weak: easy to guess. Make it longer, or use a suggested one.")
                                : sheet.strength === 2 ? qsTr("Fair. A few more words or characters make it strong.")
                                : qsTr("Strong")
                            font.pixelSize: PTheme.fontSmall + 1
                            color: sheet.strength <= 1 ? PTheme.warning : PTheme.textSecondary
                        }
                    }
                    Text {
                        font.family: PTheme.fontFamily
                        text: pass2.text.length > 0 && pass1.text !== pass2.text ? qsTr("The two passwords aren't the same.") : ""
                        visible: text !== ""
                        font.pixelSize: PTheme.fontSmall + 1
                        color: PTheme.warning
                    }
                    Row {
                        spacing: 14
                        PButton {
                            kind: "link"
                            text: qsTr("Suggest a strong password")
                            onClicked: {
                                const pw = Transfer.suggestPassword()
                                pass1.text = pw
                                pass2.text = pw
                                sheet.showPasswords = true
                                copied.visible = false
                            }
                        }
                        PButton {
                            kind: "link"
                            text: sheet.showPasswords ? qsTr("Hide") : qsTr("Show")
                            onClicked: sheet.showPasswords = !sheet.showPasswords
                        }
                        PButton {
                            kind: "link"
                            visible: sheet.showPasswords && pass1.text.length > 0
                            text: qsTr("Copy")
                            onClicked: {
                                pass1.selectAll()
                                pass1.copy()
                                pass1.deselect()
                                copied.visible = true
                                copiedTimer.restart()
                            }
                        }
                        Text {
                            font.family: PTheme.fontFamily
                            id: copied
                            visible: false
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Copied")
                            font.pixelSize: PTheme.fontSmall + 1
                            color: PTheme.textSecondary
                            Timer { id: copiedTimer; interval: 6000; onTriggered: copied.visible = false }
                        }
                    }
                }
            }

            Item {
                width: parent.width
                height: 32
                Text {
                    font.family: PTheme.fontFamily
                    anchors.verticalCenter: parent.verticalCenter
                    text: sheet.allIds.length === 1 ? qsTr("1 connection") : qsTr("%1 connections").arg(sheet.allIds.length)
                    font.pixelSize: PTheme.fontBody
                    color: PTheme.textSecondary
                }
                Row {
                    anchors.right: parent.right
                    spacing: 8
                    PButton { text: qsTr("Cancel"); onClicked: sheet.close() }
                    PButton {
                        kind: "primary"
                        text: qsTr("Export…")
                        enabled: sheet.allIds.length > 0 && sheet.passwordsReady
                        onClicked: {
                            saveDialog.currentFolder = StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
                            saveDialog.selectedFile = saveDialog.currentFolder + "/" + Transfer.suggestedName(sheet.chosenIds)
                            saveDialog.open()
                        }
                    }
                }
            }
        }
    }

    FileDialog {
        id: saveDialog
        title: qsTr("Export connections")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "phr"
        nameFilters: [qsTr("Phosphor connections (*.phr)")]
        onAccepted: {
            const n = sheet.allIds.length
            const error = Transfer.exportFile(sheet.allIds, selectedFile,
                                              sheet.withPasswords && sheet.passwordCount > 0 ? pass1.text : "")
            pass1.text = ""
            pass2.text = ""
            if (error) { sheet.failed(error); return }
            sheet.close()
            const file = decodeURIComponent(String(selectedFile).split("/").pop())
            sheet.finished(n === 1 ? qsTr("Exported 1 connection to %1").arg(file)
                                   : qsTr("Exported %1 connections to %2").arg(n).arg(file))
        }
    }
}
