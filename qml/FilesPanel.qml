import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

// The remote file browser beside an SSH terminal (SFTP over the same
// connection) or a remote screen, VNC, RDP or SPICE (SFTP over its own SSH
// connection): browse, drop files in to upload, download, rename, delete.
Rectangle {
    id: panel
    property var files: null                 // FileBrowser
    property bool hasTerminal: true          // false beside a remote screen: no "in the terminal" items
    property string note: ""                 // while its own SSH connection isn't ready
    property bool canRetry: false
    signal retry()
    readonly property var transfers: files ? files.transfers : null
    signal closeRequested()
    signal focusTerminal()

    color: PTheme.chromePanel

    // Session colours: the session area stays dark in both themes.
    readonly property color line: PTheme.chromeLine
    readonly property color text: PTheme.chromeText
    readonly property color textDim: PTheme.chromeTextSecondary
    readonly property color textFaint: PTheme.chromeTextTertiary
    readonly property color hover: PTheme.chromeHover
    readonly property color selectedColor: Qt.alpha(PTheme.glow, 0.16)
    readonly property int toggleModifier: Qt.platform.os === "osx" ? Qt.MetaModifier : Qt.ControlModifier

    // Selection, by name; selectionRev bumps so bindings re-evaluate.
    property var selected: ({})
    property int selectionRev: 0
    property int anchorIndex: -1
    function isSelected(name) { selectionRev; return selected[name] === true }
    function selectedNames() { selectionRev; return Object.keys(selected).filter(n => selected[n]) }
    function clearSelection() { selected = ({}); selectionRev++ }
    function selectOnly(name, index) { const s = {}; s[name] = true; selected = s; anchorIndex = index; selectionRev++ }
    function toggle(name, index) { selected[name] = !selected[name]; anchorIndex = index; selectionRev++ }
    function selectRange(index) {
        if (anchorIndex < 0) { selectOnly(list.itemAtIndex(index).name, index); return }
        const s = {}
        for (let i = Math.min(anchorIndex, index); i <= Math.max(anchorIndex, index); ++i) {
            const it = list.itemAtIndex(i)
            if (it) s[it.name] = true
        }
        selected = s
        selectionRev++
    }

    function show() {
        if (files && files.path === "" && !files.loading) files.open("")
    }
    function activate(name, isDir) {
        if (isDir) { clearSelection(); files.openChild(name) }
        else files.download([name])
    }
    function startUpload(urls) {
        if (!urls || urls.length === 0) return
        const clash = files.conflicts(urls)
        if (clash.length > 0) {
            replaceConfirm.urls = urls
            replaceConfirm.names = clash
            replaceConfirm.open()
        } else {
            files.upload(urls)
        }
    }

    Connections {
        target: panel.files
        function onPathChanged() { panel.clearSelection(); panel.anchorIndex = -1 }
        function onNotice(text) { toast.show(text) }
    }

    // Left edge
    Rectangle { width: 1; height: parent.height; color: panel.line }

    // ---- header ----
    Item {
        id: head
        x: 1
        width: parent.width - 1
        height: 42
        Text {
            font.family: PTheme.fontFamily
            x: 14
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Files")
            font.pixelSize: PTheme.fontBody + 1
            font.weight: Font.DemiBold
            color: panel.text
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            spacing: 0
            PanelIcon {
                iconName: "download"
                tip: panel.selectedNames().length > 1 ? qsTr("Download %1 items").arg(panel.selectedNames().length)
                                                      : qsTr("Download")
                enabled: panel.selectedNames().length > 0
                onClicked: panel.files.download(panel.selectedNames())
            }
            PanelIcon {
                id: uploadButton
                iconName: "upload"
                tip: qsTr("Upload")
                onClicked: uploadMenu.popup(uploadButton, 0, uploadButton.height + 2)
            }
            PanelIcon { iconName: "folder-plus"; tip: qsTr("New folder"); onClicked: nameDialog.ask("mkdir", "") }
            PanelIcon {
                iconName: "eye"
                tip: panel.files && panel.files.showHidden ? qsTr("Hide hidden files") : qsTr("Show hidden files")
                checked: panel.files && panel.files.showHidden
                onClicked: panel.files.showHidden = !panel.files.showHidden
            }
            PanelIcon { iconName: "refresh"; tip: qsTr("Refresh"); onClicked: panel.files.refresh() }
            PanelIcon { iconName: "close"; tip: qsTr("Hide files"); onClicked: panel.closeRequested() }
        }
    }

    // ---- path ----
    Rectangle {
        id: pathBar
        anchors.top: head.bottom
        x: 10
        width: parent.width - 20
        height: 30
        radius: 7
        color: PTheme.chromeSunken
        border.color: pathInput.activeFocus ? Qt.alpha(PTheme.accent, 0.7) : panel.line

        Row {
            id: navButtons
            x: 2
            anchors.verticalCenter: parent.verticalCenter
            PanelIcon { width: 28; height: 28; iconSize: 15; iconName: "up"; tip: qsTr("Enclosing folder"); enabled: panel.files && panel.files.path !== "/"; onClicked: panel.files.up() }
            PanelIcon { width: 28; height: 28; iconSize: 15; iconName: "home"; tip: qsTr("Home folder"); onClicked: panel.files.goHome() }
        }
        TextInput {
            id: pathInput
            anchors.left: navButtons.right
            anchors.leftMargin: 6
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            clip: true
            text: panel.files ? panel.files.path : ""
            font.pixelSize: PTheme.fontSmall + 1
            font.family: PTheme.monoFamily
            color: panel.text
            selectionColor: Qt.alpha(PTheme.accent, 0.4)
            selectByMouse: true
            onAccepted: { panel.files.open(text.trim()); list.forceActiveFocus() }
            Keys.onEscapePressed: { text = panel.files.path; list.forceActiveFocus() }
        }
    }

    // ---- loading bar ----
    Rectangle {
        anchors.top: pathBar.bottom
        anchors.topMargin: 6
        x: 1
        width: parent.width - 1
        height: 2
        color: "transparent"
        clip: true
        visible: panel.files && panel.files.loading
        Rectangle {
            width: parent.width / 3
            height: 2
            color: PTheme.accent
            NumberAnimation on x { from: -width; to: parent.width; duration: 900; loops: Animation.Infinite; running: parent.visible }
        }
    }

    // ---- error ----
    Rectangle {
        id: errorBar
        anchors.top: pathBar.bottom
        anchors.topMargin: 10
        x: 10
        width: parent.width - 20
        height: visible ? errText.implicitHeight + 16 : 0
        visible: panel.files && panel.files.error !== ""
        radius: 7
        color: Qt.alpha(PTheme.danger, 0.14)
        border.color: Qt.alpha(PTheme.danger, 0.45)
        Text {
            font.family: PTheme.fontFamily
            id: errText
            x: 10; y: 8
            width: parent.width - 40
            wrapMode: Text.Wrap
            text: panel.files ? panel.files.error : ""
            font.pixelSize: PTheme.fontSmall + 1
            color: PTheme.chromeDanger
        }
        PanelIcon {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 3
            width: 28; height: 28; iconSize: 14
            iconName: "close"
            onClicked: panel.files.clearError()
        }
    }

    // ---- column titles ----
    Item {
        id: columns
        anchors.top: errorBar.visible ? errorBar.bottom : pathBar.bottom
        anchors.topMargin: 8
        x: 1
        width: parent.width - 1
        height: 22
        Text { font.family: PTheme.fontFamily; x: 40; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Name"); font.pixelSize: PTheme.fontSmall; color: panel.textFaint }
        Text { font.family: PTheme.fontFamily; x: parent.width - 196; width: 70; horizontalAlignment: Text.AlignRight; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Size"); font.pixelSize: PTheme.fontSmall; color: panel.textFaint; visible: panel.width > 330 }
        Text { font.family: PTheme.fontFamily; x: parent.width - 116; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Modified"); font.pixelSize: PTheme.fontSmall; color: panel.textFaint; visible: panel.width > 330 }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: panel.line }
    }

    // ---- list ----
    ListView {
        id: list
        anchors.top: columns.bottom
        anchors.bottom: transfersBox.top
        x: 1
        width: parent.width - 1
        clip: true
        model: panel.files
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: true
        activeFocusOnTab: true
        ScrollBar.vertical: ScrollBar {}

        delegate: Rectangle {
            id: row
            required property int index
            required property string name
            required property bool isDir
            required property bool isLink
            required property string sizeText
            required property string modifiedText
            required property string permissions
            required property string kind
            readonly property bool selected: panel.isSelected(name)
            width: list.width
            height: 30
            color: selected ? panel.selectedColor : rowMouse.containsMouse ? panel.hover : "transparent"

            PIcon {
                x: 14
                anchors.verticalCenter: parent.verticalCenter
                name: row.isDir ? "folder" : "file"
                size: 16
                color: row.isDir ? PTheme.glow
                     : row.kind === "image" ? "#C98BE8"
                     : row.kind === "archive" ? "#E5C15A"
                     : row.kind === "exec" ? "#F0605A"
                     : row.kind === "text" ? "#5AA8F0" : panel.textDim
            }
            Text {
                font.family: PTheme.fontFamily
                x: 40
                width: (panel.width > 330 ? parent.width - 196 : parent.width - 20) - x - 8
                anchors.verticalCenter: parent.verticalCenter
                text: row.name + (row.isLink ? "  →" : "")
                elide: Text.ElideMiddle
                font.pixelSize: PTheme.fontBody
                color: row.name.startsWith(".") ? panel.textDim : panel.text
            }
            Text {
                x: parent.width - 196
                width: 70
                horizontalAlignment: Text.AlignRight
                anchors.verticalCenter: parent.verticalCenter
                visible: panel.width > 330
                text: row.sizeText
                font.pixelSize: PTheme.fontSmall + 1
                font.family: PTheme.monoFamily
                color: panel.textDim
            }
            Text {
                font.family: PTheme.fontFamily
                x: parent.width - 116
                width: 108
                anchors.verticalCenter: parent.verticalCenter
                visible: panel.width > 330
                text: row.modifiedText
                elide: Text.ElideRight
                font.pixelSize: PTheme.fontSmall + 1
                color: panel.textDim
            }

            MouseArea {
                id: rowMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onPressed: (m) => {
                    list.forceActiveFocus()
                    list.currentIndex = row.index
                    if (m.button === Qt.RightButton) {
                        if (!row.selected) panel.selectOnly(row.name, row.index)
                        rowMenu.popup()
                    } else if (m.modifiers & Qt.ShiftModifier) {
                        panel.selectRange(row.index)
                    } else if (m.modifiers & panel.toggleModifier) {
                        panel.toggle(row.name, row.index)
                    } else {
                        panel.selectOnly(row.name, row.index)
                    }
                }
                onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) panel.activate(row.name, row.isDir) }
            }
            ToolTip.visible: rowMouse.containsMouse && rowMouse.pressedButtons === 0
            ToolTip.delay: 1200
            ToolTip.text: row.permissions + (row.sizeText ? "  ·  " + row.sizeText : "") + (row.modifiedText ? "  ·  " + row.modifiedText : "")
        }

        // Click on empty space clears the selection.
        MouseArea {
            z: -1
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressed: (m) => {
                list.forceActiveFocus()
                panel.clearSelection()
                if (m.button === Qt.RightButton) folderMenu.popup()
            }
        }

        Keys.onReturnPressed: {
            const it = list.itemAtIndex(list.currentIndex)
            if (it) panel.activate(it.name, it.isDir)
        }
        Keys.onPressed: (e) => {
            if ((e.key === Qt.Key_Backspace || e.key === Qt.Key_Delete) && panel.selectedNames().length > 0) {
                deleteConfirm.names = panel.selectedNames()
                deleteConfirm.open()
                e.accepted = true
            } else if (e.key === Qt.Key_Up && (e.modifiers & panel.toggleModifier)) {
                panel.files.up()
                e.accepted = true
            } else if (e.key === Qt.Key_Down && (e.modifiers & panel.toggleModifier)) {
                const it = list.itemAtIndex(list.currentIndex)
                if (it) panel.activate(it.name, it.isDir)
                e.accepted = true
            }
        }
        onCurrentIndexChanged: {
            const it = list.itemAtIndex(currentIndex)
            if (it && activeFocus && !panel.isSelected(it.name)) panel.selectOnly(it.name, currentIndex)
        }

        // Empty folder / not loaded yet
        Column {
            anchors.centerIn: parent
            width: parent.width - 40
            spacing: 8
            visible: list.count === 0 && panel.files && !panel.files.loading
            PIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "folder"; size: 30; color: panel.textFaint }
            Text {
                font.family: PTheme.fontFamily
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: panel.files && panel.files.error !== "" && panel.files.path === ""
                      ? qsTr("Files aren't available on this connection.")
                      : qsTr("This folder is empty.\nDrop files here to upload them.")
                font.pixelSize: PTheme.fontBody
                color: panel.textDim
            }
        }
    }

    // Drop files from Finder / Explorer to upload them here.
    DropArea {
        id: drop
        anchors.fill: list
        keys: ["text/uri-list"]
        onDropped: (d) => {
            if (d.hasUrls) {
                d.acceptProposedAction()
                panel.startUpload(d.urls)
            }
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: 6
            visible: drop.containsDrag
            radius: 10
            color: Qt.alpha(PTheme.accent, 0.10)
            border.color: PTheme.accent
            border.width: 1.5
            Column {
                anchors.centerIn: parent
                spacing: 6
                PIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "upload"; size: 26; color: PTheme.glow }
                Text {
                    font.family: PTheme.fontFamily
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("Upload to %1").arg(panel.files ? panel.files.path : "")
                    font.pixelSize: PTheme.fontBody
                    color: PTheme.glow
                }
            }
        }
    }

    // ---- transfers ----
    Rectangle {
        id: transfersBox
        anchors.bottom: parent.bottom
        x: 1
        width: parent.width - 1
        readonly property int rows: panel.transfers ? Math.min(panel.transfers.count, 4) : 0
        height: rows > 0 ? 34 + rows * 50 : 0
        visible: rows > 0
        color: PTheme.chromeSunken
        Rectangle { width: parent.width; height: 1; color: panel.line }
        Text {
            font.family: PTheme.fontFamily
            x: 14
            y: 10
            text: panel.transfers && panel.transfers.activeCount > 0
                  ? qsTr("Transfers · %1 active").arg(panel.transfers.activeCount) : qsTr("Transfers")
            font.pixelSize: PTheme.fontSmall + 1
            font.weight: Font.DemiBold
            color: panel.textDim
        }
        Text {
            font.family: PTheme.fontFamily
            anchors.right: parent.right
            anchors.rightMargin: 14
            y: 10
            text: qsTr("Clear")
            visible: panel.transfers && panel.transfers.count > panel.transfers.activeCount
            font.pixelSize: PTheme.fontSmall + 1
            color: clearMouse.containsMouse ? panel.text : panel.textDim
            MouseArea { id: clearMouse; anchors.fill: parent; anchors.margins: -4; hoverEnabled: true; onClicked: panel.transfers.clearFinished() }
        }
        ListView {
            y: 32
            width: parent.width
            height: parent.height - 32
            clip: true
            model: panel.transfers
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                id: tr
                required property var transferId
                required property string name
                required property bool upload
                required property real progress
                required property string state
                required property string detail
                readonly property bool active: state === "running" || state === "preparing"
                width: ListView.view.width
                height: 50
                PIcon {
                    x: 14; y: 9
                    name: tr.upload ? "upload" : "download"
                    size: 15
                    color: tr.state === "failed" ? PTheme.danger : tr.state === "done" ? PTheme.glow : panel.textDim
                }
                Text {
                    font.family: PTheme.fontFamily
                    x: 38; y: 8
                    width: parent.width - x - 44
                    text: tr.name
                    elide: Text.ElideMiddle
                    font.pixelSize: PTheme.fontBody
                    color: panel.text
                }
                Rectangle {
                    x: 38; y: 28
                    width: parent.width - x - 44
                    height: 3
                    radius: 1.5
                    visible: tr.active
                    color: PTheme.chromeRaised
                    Rectangle {
                        width: parent.width * tr.progress
                        height: parent.height
                        radius: 1.5
                        color: PTheme.accent
                        Behavior on width { NumberAnimation { duration: 150 } }
                    }
                }
                Text {
                    font.family: PTheme.fontFamily
                    x: 38
                    y: tr.active ? 33 : 27
                    width: parent.width - x - 44
                    text: tr.detail
                    elide: Text.ElideRight
                    font.pixelSize: PTheme.fontSmall
                    color: tr.state === "failed" ? PTheme.chromeDanger : panel.textFaint
                }
                PanelIcon {
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    y: 8
                    width: 28; height: 28; iconSize: tr.active ? 13 : 15
                    iconName: tr.active ? "close" : "search"
                    visible: tr.active || (tr.state === "done")
                    tip: tr.active ? qsTr("Cancel") : (tr.upload ? qsTr("Show the original") : (Qt.platform.os === "osx" ? qsTr("Show in Finder") : Qt.platform.os === "windows" ? qsTr("Show in Explorer") : qsTr("Show in folder")))
                    onClicked: tr.active ? panel.transfers.cancel(tr.transferId) : panel.transfers.reveal(tr.transferId)
                }
            }
        }
    }

    // ---- toast ----
    Rectangle {
        id: toast
        property string message
        function show(t) { message = t; opacity = 1; toastTimer.restart() }
        anchors.horizontalCenter: list.horizontalCenter
        anchors.bottom: transfersBox.top
        anchors.bottomMargin: 12
        width: toastText.implicitWidth + 24
        height: 28
        radius: 14
        opacity: 0
        visible: opacity > 0
        color: PTheme.chromeRaised
        border.color: panel.line
        Behavior on opacity { NumberAnimation { duration: 200 } }
        Text { font.family: PTheme.fontFamily; id: toastText; anchors.centerIn: parent; text: toast.message; font.pixelSize: PTheme.fontSmall + 1; color: panel.text }
        Timer { id: toastTimer; interval: 2200; onTriggered: toast.opacity = 0 }
    }

    // ---- menus and dialogs ----
    Menu {
        id: rowMenu
        readonly property var names: panel.selectedNames()
        readonly property bool single: names.length === 1
        readonly property var first: single ? list.itemAtIndex(list.currentIndex) : null
        readonly property bool firstIsDir: first ? first.isDir : false
        PMenuItem {
            iconName: rowMenu.firstIsDir ? "folder" : "download"
            text: rowMenu.firstIsDir ? qsTr("Open") : qsTr("Download")
            visible: rowMenu.single
            height: visible ? implicitHeight : 0
            onTriggered: panel.activate(rowMenu.names[0], rowMenu.firstIsDir)
        }
        PMenuItem {
            iconName: "download"
            text: rowMenu.single ? (rowMenu.firstIsDir ? qsTr("Download folder") : qsTr("Download again"))
                                 : qsTr("Download %1 items").arg(rowMenu.names.length)
            visible: !rowMenu.single || rowMenu.firstIsDir
            height: visible ? implicitHeight : 0
            onTriggered: panel.files.download(rowMenu.names)
        }
        PMenuItem { iconName: "download"; text: qsTr("Download to…"); onTriggered: { downloadDialog.names = rowMenu.names; downloadDialog.open() } }
        MenuSeparator {}
        PMenuItem {
            iconName: "pencil"
            text: qsTr("Rename…")
            enabled: rowMenu.single
            onTriggered: nameDialog.ask("rename", rowMenu.names[0])
        }
        PMenuItem { iconName: "file"; text: qsTr("Copy path"); enabled: rowMenu.single; onTriggered: panel.files.copyPath(rowMenu.names[0]) }
        PMenuItem {
            iconName: "terminal"
            text: qsTr("Go there in the terminal")
            visible: panel.hasTerminal && rowMenu.single && rowMenu.firstIsDir
            height: visible ? implicitHeight : 0
            onTriggered: { panel.files.changeTerminalFolder(rowMenu.names[0]); panel.focusTerminal() }
        }
        MenuSeparator {}
        PMenuItem {
            iconName: "trash"
            text: rowMenu.single ? qsTr("Delete…") : qsTr("Delete %1 items…").arg(rowMenu.names.length)
            onTriggered: { deleteConfirm.names = rowMenu.names; deleteConfirm.open() }
        }
    }

    Menu {
        id: uploadMenu
        PMenuItem { iconName: "upload"; text: qsTr("Upload files…"); onTriggered: uploadDialog.open() }
        PMenuItem { iconName: "upload"; text: qsTr("Upload a folder…"); onTriggered: uploadFolderDialog.open() }
    }

    Menu {
        id: folderMenu
        PMenuItem { iconName: "upload"; text: qsTr("Upload files…"); onTriggered: uploadDialog.open() }
        PMenuItem { iconName: "upload"; text: qsTr("Upload a folder…"); onTriggered: uploadFolderDialog.open() }
        PMenuItem { iconName: "folder-plus"; text: qsTr("New folder…"); onTriggered: nameDialog.ask("mkdir", "") }
        MenuSeparator {}
        PMenuItem { iconName: "file"; text: qsTr("Copy path"); onTriggered: panel.files.copyPath("") }
        PMenuItem {
            iconName: "terminal"
            text: qsTr("Go here in the terminal")
            visible: panel.hasTerminal
            height: visible ? implicitHeight : 0
            onTriggered: { panel.files.changeTerminalFolder(""); panel.focusTerminal() }
        }
        PMenuItem { iconName: "refresh"; text: qsTr("Refresh"); onTriggered: panel.files.refresh() }
    }

    FileDialog {
        id: uploadDialog
        title: qsTr("Upload to %1").arg(panel.files ? panel.files.path : "")
        fileMode: FileDialog.OpenFiles
        onAccepted: panel.startUpload(selectedFiles)
    }
    FolderDialog {
        id: uploadFolderDialog
        title: qsTr("Upload a folder to %1").arg(panel.files ? panel.files.path : "")
        onAccepted: panel.startUpload([selectedFolder])
    }
    FolderDialog {
        id: downloadDialog
        property var names: []
        title: qsTr("Download to")
        onAccepted: panel.files.download(names, selectedFolder)
    }

    PDialog {
        id: deleteConfirm
        property var names: []
        text: names.length === 1 ? qsTr("Delete “%1”?").arg(names[0]) : qsTr("Delete %1 items?").arg(names.length)
        informativeText: qsTr("They're deleted from the server right away, including everything inside folders. This can't be undone.")
        confirmText: qsTr("Delete")
        destructive: true
        onAccepted: { panel.files.remove(names); panel.clearSelection() }
    }
    PDialog {
        id: replaceConfirm
        property var urls: []
        property var names: []
        text: names.length === 1 ? qsTr("Replace “%1”?").arg(names[0]) : qsTr("Replace %1 items?").arg(names.length)
        informativeText: qsTr("Something with the same name is already in %1. Uploading replaces it.").arg(panel.files ? panel.files.path : "")
        confirmText: qsTr("Replace")
        onAccepted: panel.files.upload(urls)
    }

    // New folder / rename
    Popup {
        id: nameDialog
        property string mode: "mkdir"
        property string original: ""
        function ask(m, name) {
            mode = m
            original = name
            nameField.text = m === "mkdir" ? qsTr("New folder") : name
            open()
            nameField.forceActiveFocus()
            const dot = name.lastIndexOf(".")
            if (m === "rename" && dot > 0) nameField.select(0, dot)
            else nameField.selectAll()
        }
        function commit() {
            if (mode === "mkdir") panel.files.makeFolder(nameField.text)
            else panel.files.rename(original, nameField.text)
            close()
            list.forceActiveFocus()
        }
        parent: panel
        x: 16
        y: 90
        width: panel.width - 32
        modal: true
        dim: false
        padding: 16
        background: Rectangle { radius: 10; color: PTheme.chromeRaised; border.color: panel.line }
        contentItem: Column {
            spacing: 10
            Text {
                font.family: PTheme.fontFamily
                text: nameDialog.mode === "mkdir" ? qsTr("New folder in %1").arg(panel.files ? panel.files.path : "")
                                                  : qsTr("Rename “%1”").arg(nameDialog.original)
                width: parent.width
                elide: Text.ElideMiddle
                font.pixelSize: PTheme.fontBody + 1
                font.weight: Font.DemiBold
                color: panel.text
            }
            Rectangle {
                width: parent.width
                height: 32
                radius: 7
                color: PTheme.chromeSunken
                border.color: Qt.alpha(PTheme.accent, 0.7)
                TextInput {
                    font.family: PTheme.fontFamily
                    id: nameField
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: TextInput.AlignVCenter
                    font.pixelSize: PTheme.fontBody
                    color: panel.text
                    selectionColor: Qt.alpha(PTheme.accent, 0.4)
                    selectByMouse: true
                    clip: true
                    onAccepted: nameDialog.commit()
                    Keys.onEscapePressed: nameDialog.close()
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                PButton { text: qsTr("Cancel"); onClicked: nameDialog.close() }
                PButton {
                    kind: "primary"
                    text: nameDialog.mode === "mkdir" ? qsTr("Create") : qsTr("Rename")
                    enabled: nameField.text.trim() !== "" && nameField.text.indexOf("/") < 0
                    onClicked: nameDialog.commit()
                }
            }
        }
    }

    component PanelIcon: Rectangle {
        id: pi
        property string iconName
        property string tip
        property bool checked: false
        property int iconSize: 16
        signal clicked()
        width: 30; height: 30
        radius: 6
        opacity: enabled ? 1 : 0.35
        color: checked ? Qt.alpha(PTheme.accent, 0.16) : (piMouse.containsMouse ? PTheme.chromeHover : "transparent")
        PIcon { anchors.centerIn: parent; name: pi.iconName; size: pi.iconSize; color: pi.checked ? PTheme.glow : PTheme.chromeTextSecondary }
        activeFocusOnTab: enabled
        Accessible.role: Accessible.Button
        Accessible.name: pi.tip
        Accessible.onPressAction: pi.clicked()
        Keys.onReturnPressed: pi.clicked()
        Keys.onSpacePressed: pi.clicked()
        FocusRing { shown: pi.activeFocus; gap: 0; cornerRadius: 6 }
        MouseArea { id: piMouse; anchors.fill: parent; hoverEnabled: true; onClicked: pi.clicked() }
        ToolTip.visible: piMouse.containsMouse && pi.tip !== ""
        ToolTip.delay: 500
        ToolTip.text: tip
    }

    // Not ready yet: connecting, signing in, or it couldn't connect.
    Rectangle {
        anchors.fill: parent
        anchors.topMargin: head.height
        visible: panel.note !== ""
        color: panel.color
        MouseArea { anchors.fill: parent } // nothing underneath while this shows
        Column {
            anchors.centerIn: parent
            width: parent.width - 48
            spacing: 12
            PIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "folder"; size: 30; color: panel.textFaint }
            Text {
                font.family: PTheme.fontFamily
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: panel.note
                font.pixelSize: PTheme.fontBody
                color: panel.textDim
            }
            PButton {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: panel.canRetry
                text: qsTr("Try again")
                onClicked: panel.retry()
            }
        }
    }
}
