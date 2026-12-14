import QtQuick
import QtQuick.Controls.Basic

// Import a .phr file: shows what's in it, ticks what's new, and asks
// what to do with connections that are already here.
Popup {
    id: sheet
    signal finished(string message)
    signal failed(string message)

    property string fileName: ""
    property bool hasPasswords: false
    property bool unlocked: false
    property bool wrongPassword: false
    // [{kind: "group", name, ids} | {kind: "conn", item, indent}]
    property var rows: []
    property var items: []
    // id in the file → "add" | "replace" | "skip"
    property var choices: ({})
    property int rev: 0

    readonly property int chosenCount: { rev; return Object.keys(choices).filter(k => choices[k] !== "skip").length }

    modal: true
    dim: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(580, parent ? parent.width - 60 : 580)
    height: Math.min(640, parent ? parent.height - 60 : 640)
    padding: 0
    closePolicy: Popup.CloseOnEscape
    background: Rectangle { radius: PTheme.radiusLarge; color: PTheme.window; border.color: PTheme.border }
    onClosed: Transfer.clear()

    function openFile(url) {
        const r = Transfer.readFile(url)
        if (r.error) { failed(r.error); return }
        fileName = r.fileName
        hasPasswords = r.hasPasswords
        unlocked = false
        wrongPassword = false
        passField.text = ""
        items = r.items
        const groups = []
        const byGroup = {}
        for (const it of items) {
            if (!(it.group in byGroup)) { byGroup[it.group] = []; groups.push(it.group) }
            byGroup[it.group].push(it)
        }
        // Named groups first, then the connections without one.
        groups.sort((a, b) => (a === "") - (b === "") || a.localeCompare(b))
        const hasGroups = groups.some(g => g !== "")
        const out = []
        const ch = {}
        for (const g of groups) {
            if (hasGroups) out.push({ kind: "group", name: g, ids: byGroup[g].map(it => it.id) })
            for (const it of byGroup[g]) {
                out.push({ kind: "conn", item: it, indent: hasGroups })
                ch[it.id] = it.matchId ? "skip" : "add"
            }
        }
        rows = out
        choices = ch
        rev++
        list.positionViewAtBeginning()
        open()
    }

    function tick(ids, on) {
        const ch = choices
        for (const id of ids) {
            const it = items.find(i => i.id === id)
            ch[id] = !on ? "skip" : (it && it.matchId ? (ch[id] === "add" ? "add" : "replace") : "add")
        }
        choices = ch
        rev++
    }

    function setChoice(id, value) {
        const ch = choices
        ch[id] = value
        choices = ch
        rev++
    }

    function tryUnlock() {
        unlocked = Transfer.unlock(passField.text)
        wrongPassword = !unlocked
        if (unlocked) passField.text = ""
    }

    function doImport() {
        const r = Transfer.importSelected(choices)
        close()
        let msg = r.connections === 1 ? qsTr("Imported 1 connection") : qsTr("Imported %1 connections").arg(r.connections)
        if (r.groups === 1) msg += qsTr(", in 1 new group")
        else if (r.groups > 1) msg += qsTr(", in %1 new groups").arg(r.groups)
        if (r.passwords === 1) msg += qsTr(", with 1 password")
        else if (r.passwords > 1) msg += qsTr(", with %1 passwords").arg(r.passwords)
        finished(msg)
    }

    contentItem: Item {
        Column {
            id: header
            x: 22; y: 18
            width: parent.width - 44
            spacing: 4
            Text {
                font.family: PTheme.fontFamily
                text: qsTr("Import connections")
                font.pixelSize: PTheme.fontTitle
                font.weight: Font.Bold
                color: PTheme.text
            }
            Text {
                width: parent.width
                elide: Text.ElideMiddle
                text: sheet.fileName
                font.pixelSize: PTheme.fontBody
                font.family: PTheme.monoFamily
                color: PTheme.textSecondary
            }

            // Passwords in the file
            Rectangle {
                visible: sheet.hasPasswords
                width: parent.width
                height: pwCol.implicitHeight + 20
                radius: PTheme.radius
                color: sheet.unlocked ? PTheme.successSoft : PTheme.surfaceRaised
                border.color: PTheme.border
                Column {
                    id: pwCol
                    x: 12; y: 10
                    width: parent.width - 24
                    spacing: 8
                    Text {
                        font.family: PTheme.fontFamily
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: sheet.unlocked
                              ? qsTr("✓ The saved passwords will be imported too, into your %1.").arg(Credentials.storeName())
                              : qsTr("This file includes saved passwords. Type the file's password to import them too, or import without them.")
                        font.pixelSize: PTheme.fontBody
                        color: PTheme.text
                    }
                    Row {
                        visible: !sheet.unlocked
                        spacing: 8
                        PTextField {
                            id: passField
                            width: 240
                            echoMode: TextInput.Password
                            placeholderText: qsTr("Password for this file")
                            onAccepted: sheet.tryUnlock()
                            onTextChanged: sheet.wrongPassword = false
                        }
                        PButton { text: qsTr("Unlock"); enabled: passField.text.length > 0; onClicked: sheet.tryUnlock() }
                    }
                    Text {
                        font.family: PTheme.fontFamily
                        visible: sheet.wrongPassword
                        text: qsTr("That password doesn't open this file.")
                        font.pixelSize: PTheme.fontSmall + 1
                        color: PTheme.warning
                    }
                }
            }
            Item { width: 1; height: 4 }
        }

        Rectangle {
            id: listBox
            x: 22
            anchors.top: header.bottom
            anchors.topMargin: 6
            anchors.bottom: footer.top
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
                    readonly property var item: isGroup ? null : modelData.item
                    readonly property string choice: { sheet.rev; return isGroup || !item ? "" : (sheet.choices[item.id] || "skip") }
                    readonly property int ticked: {
                        sheet.rev
                        if (!isGroup) return choice !== "skip" ? 2 : 0
                        const n = modelData.ids.filter(id => sheet.choices[id] !== "skip").length
                        return n === 0 ? 0 : (n === modelData.ids.length ? 2 : 1)
                    }
                    readonly property int indentX: isGroup || !modelData.indent ? 12 : 38
                    width: ListView.view.width
                    height: isGroup ? 36 : (item.matchId ? 50 : 32)
                    color: rowMouse.containsMouse ? PTheme.rowHover : "transparent"

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: row.toggle()
                    }
                    TickBox {
                        x: row.indentX
                        y: row.isGroup || !row.item.matchId ? (parent.height - height) / 2 : 7
                        checked: row.ticked === 2
                        partial: row.ticked === 1
                    }
                    Column {
                        x: row.indentX + 28
                        width: parent.width - x - 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        Row {
                            width: parent.width
                            spacing: 8
                            PIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: row.isGroup ? "folder" : PTheme.protoIcon(row.item.proto)
                                size: 15
                                color: row.isGroup ? PTheme.textSecondary : PTheme.protoColor(row.item.proto)
                            }
                            Text {
                                font.family: PTheme.fontFamily
                                anchors.verticalCenter: parent.verticalCenter
                                text: row.isGroup ? (row.modelData.name || qsTr("No group")) : row.item.name
                                font.pixelSize: PTheme.fontBody
                                font.weight: row.isGroup ? Font.DemiBold : Font.Normal
                                color: PTheme.text
                                elide: Text.ElideRight
                                width: Math.min(implicitWidth, parent.width * 0.5)
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: row.isGroup ? row.modelData.ids.length
                                    : row.item.host + (row.item.via ? "  ·  " + qsTr("through %1").arg(row.item.viaName) : "")
                                font.pixelSize: PTheme.fontSmall + 1
                                font.family: PTheme.monoFamily
                                color: PTheme.textTertiary
                                elide: Text.ElideRight
                                width: Math.min(implicitWidth, parent.width * 0.45)
                            }
                        }
                        // Already here: replace it, or keep both
                        Row {
                            visible: !row.isGroup && !!row.item.matchId
                            spacing: 10
                            leftPadding: 23
                            Text {
                                font.family: PTheme.fontFamily
                                anchors.verticalCenter: parent.verticalCenter
                                text: row.isGroup ? "" : qsTr("Already here as “%1”").arg(row.item.matchName)
                                font.pixelSize: PTheme.fontSmall + 1
                                color: PTheme.textSecondary
                            }
                            Repeater {
                                model: row.choice === "skip" ? [] : [{ k: "replace", t: qsTr("Replace it") }, { k: "add", t: qsTr("Keep both") }]
                                Rectangle {
                                    id: seg
                                    required property var modelData
                                    readonly property bool on: row.choice === modelData.k
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: segText.implicitWidth + 16
                                    height: 20
                                    radius: 10
                                    color: on ? PTheme.accentSoft : "transparent"
                                    border.color: on ? PTheme.accent : PTheme.border
                                    Text {
                                        font.family: PTheme.fontFamily
                                        id: segText
                                        anchors.centerIn: parent
                                        text: seg.modelData.t
                                        font.pixelSize: PTheme.fontSmall
                                        color: seg.on ? PTheme.accent : PTheme.textSecondary
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: sheet.setChoice(row.item.id, seg.modelData.k)
                                    }
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: seg.modelData.t
                                    Accessible.checked: seg.on
                                    Accessible.onPressAction: sheet.setChoice(row.item.id, seg.modelData.k)
                                }
                            }
                        }
                    }
                    function toggle() {
                        if (row.isGroup) sheet.tick(row.modelData.ids, row.ticked !== 2)
                        else sheet.tick([row.item.id], row.ticked !== 2)
                    }
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: row.isGroup ? (row.modelData.name || qsTr("No group")) : row.item.name
                    Accessible.checked: row.ticked === 2
                    Accessible.onPressAction: toggle()
                    Accessible.onToggleAction: toggle()
                }
            }
        }

        Item {
            id: footer
            x: 22
            width: parent.width - 44
            height: 32
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16
            Text {
                font.family: PTheme.fontFamily
                anchors.verticalCenter: parent.verticalCenter
                text: sheet.chosenCount === 1 ? qsTr("1 connection") : qsTr("%1 connections").arg(sheet.chosenCount)
                font.pixelSize: PTheme.fontBody
                color: PTheme.textSecondary
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                PButton { text: qsTr("Cancel"); onClicked: sheet.close() }
                PButton {
                    kind: "primary"
                    text: qsTr("Import")
                    enabled: sheet.chosenCount > 0
                    onClicked: sheet.doImport()
                }
            }
        }
    }
}
