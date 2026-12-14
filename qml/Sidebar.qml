import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

// Left column: library sections, groups and the sessions that are live
// right now (each with a small live picture of the remote screen). Each of
// the three sections folds up with a click on its title, so a long list of
// groups or sessions still fits; Phosphor remembers which are folded.
Rectangle {
    id: sidebar
    // "all" | "favorites" | "recent" | "history" | "group:<name>" | "session:<id>"
    property string selection: "all"
    // Side by side: the session shown next to the selected one.
    property string besideSessionId: ""
    signal selected(string key)
    // The group whose name is being typed in place.
    property string renaming: ""
    function startRename(name) { renaming = name }
    function finishRename(from, to) {
        renaming = ""
        to = to.trim()
        if (to === "" || to === from) return
        const wasSelected = selection === "group:" + from
        Store.renameGroup(from, to)
        if (wasSelected) selected("group:" + to)
    }
    signal newRequested()
    signal settingsRequested()
    // A connection was dropped on another group: Main offers Undo.
    signal movedToGroup(string connectionId, string from, string to)

    color: PTheme.sidebar

    // Bumped every few seconds so live thumbnails reload.
    property int tick: 0
    Timer {
        interval: 3000
        repeat: true
        running: Sessions.count > 0
        onTriggered: sidebar.tick++
    }

    Rectangle { // divider
        anchors.right: parent.right
        width: 1; height: parent.height
        color: PTheme.border
    }

    // App mark
    Row {
        id: brand
        x: 18
        y: 16
        spacing: 9
        Image {
            source: PTheme.logo // in the theme's colour
            sourceSize: Qt.size(26, 26)
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            font.family: PTheme.fontFamily
            text: "Phosphor"
            font.pixelSize: PTheme.fontTitle
            font.weight: Font.Bold
            font.letterSpacing: 0.3
            color: PTheme.text
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    // New connection
    Rectangle {
        id: newButton
        anchors.top: brand.bottom
        anchors.topMargin: 16
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 12
        anchors.rightMargin: 13
        height: 36
        radius: PTheme.radius
        color: newMouse.pressed ? PTheme.accentHover : (newMouse.containsMouse ? PTheme.accentSoft : "transparent")
        border.color: Qt.alpha(PTheme.accent, newMouse.containsMouse ? 0.9 : 0.55)
        border.width: 1.2
        Row {
            anchors.centerIn: parent
            spacing: 7
            PIcon { name: "plus"; size: 16; color: PTheme.accent; anchors.verticalCenter: parent.verticalCenter }
            Text {
                font.family: PTheme.fontFamily
                text: qsTr("New connection")
                font.pixelSize: PTheme.fontBody
                font.weight: Font.DemiBold
                color: PTheme.accent
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        Text {
            font.family: PTheme.fontFamily
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: Qt.platform.os === "osx" ? "⌘N" : "Ctrl+N"
            font.pixelSize: PTheme.fontSmall
            color: Qt.alpha(PTheme.accent, 0.7)
            visible: newMouse.containsMouse
        }
        MouseArea {
            id: newMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: sidebar.newRequested()
        }
    }

    Flickable {
        anchors.top: newButton.bottom
        anchors.topMargin: 8
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: settingsRow.top
        anchors.leftMargin: 12
        anchors.rightMargin: 13
        contentHeight: column.implicitHeight + 12
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            width: parent.width
            spacing: 1

            SectionHeader { id: libraryHeader; section: "library"; title: qsTr("LIBRARY") }
            Fold {
            collapsed: libraryHeader.collapsed
            SidebarItem {
                iconName: "grid"; label: qsTr("All connections"); count: Store.count
                selected: sidebar.selection === "all"
                onClicked: sidebar.selected("all")
            }
            SidebarItem {
                iconName: "star"; label: qsTr("Favorites"); count: Store.favoriteCount
                // Only once something is starred, so a short list stays simple.
                visible: Store.favoriteCount > 0 || selected
                selected: sidebar.selection === "favorites"
                onClicked: sidebar.selected("favorites")
            }
            SidebarItem {
                iconName: "clock"; label: qsTr("Recently used")
                selected: sidebar.selection === "recent"
                onClicked: sidebar.selected("recent")
            }
            SidebarItem {
                iconName: "history"; label: qsTr("Session log")
                selected: sidebar.selection === "history"
                onClicked: sidebar.selected("history")
            }
            SidebarItem {
                iconName: "nearby"; label: qsTr("Nearby")
                count: Nearby.count > 0 ? Nearby.count : -1
                selected: sidebar.selection === "nearby"
                onClicked: sidebar.selected("nearby")
            }
            }

            // Groups: "+" makes one, double-click or right-click renames,
            // and connections can be dragged onto them.
            SectionHeader {
                id: groupsHeader
                section: "groups"
                title: qsTr("GROUPS")
                foldedCount: Store.groups.length
                visible: Store.count > 0 || Store.groups.length > 0
                // Dragging a connection onto the folded title opens it, so
                // it can still be dropped on a group.
                DropArea {
                    anchors.fill: parent
                    keys: ["phosphor-connection"]
                    onEntered: if (groupsHeader.collapsed) springOpen.start()
                    onExited: springOpen.stop()
                    Timer { id: springOpen; interval: 600; onTriggered: Prefs.setSectionCollapsed("groups", false) }
                }
                Rectangle {
                    id: addGroup
                    visible: groupsHeader.hovered || Store.groups.length === 0
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 1
                    width: 22; height: 22; radius: 5
                    color: addGroupMouse.containsMouse ? PTheme.rowHover : "transparent"
                    PIcon { anchors.centerIn: parent; name: "plus"; size: 14; color: PTheme.textSecondary }
                    MouseArea {
                        id: addGroupMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            Prefs.setSectionCollapsed("groups", false)
                            sidebar.renaming = Store.addGroup()
                        }
                    }
                    ToolTip.visible: addGroupMouse.containsMouse
                    ToolTip.delay: 500
                    ToolTip.text: qsTr("New group")
                }
            }
            Fold {
            collapsed: groupsHeader.collapsed
            Repeater {
                model: Store.groups
                SidebarItem {
                    id: groupItem
                    required property var modelData
                    iconName: "folder"; label: modelData.name; count: modelData.count
                    selected: sidebar.selection === "group:" + modelData.name
                    editing: sidebar.renaming === modelData.name
                    dropHighlight: groupDrop.containsDrag
                    onClicked: sidebar.selected("group:" + modelData.name)
                    onDoubleClicked: sidebar.renaming = modelData.name
                    onRightClicked: (x, y) => { groupMenu.group = modelData.name; groupMenu.groupCount = modelData.count; groupMenu.popup(groupItem, x, y) }
                    onRenamed: (text) => sidebar.finishRename(modelData.name, text)
                    onEditCancelled: sidebar.renaming = ""
                    DropArea {
                        id: groupDrop
                        anchors.fill: parent
                        keys: ["phosphor-connection"]
                        onDropped: (drop) => {
                            const id = drop.source.connectionId
                            const from = Store.get(id).group || ""
                            const to = groupItem.modelData.name
                            if (from !== to) {
                                Store.moveToGroup(id, to)
                                sidebar.movedToGroup(id, from, to)
                            }
                            drop.accept(Qt.MoveAction)
                        }
                    }
                }
            }
            }

            // Live sessions
            SectionHeader {
                id: liveHeader
                section: "live"
                title: qsTr("LIVE")
                liveDot: true
                foldedCount: Sessions.count
                visible: Sessions.count > 0
            }
            Fold {
            collapsed: liveHeader.collapsed
            Repeater {
                model: Sessions
                LiveItem {}
            }
            }
        }
    }

    // Settings
    Rectangle {
        id: settingsRow
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 12
        anchors.rightMargin: 13
        height: 34
        radius: PTheme.radius
        color: settingsMouse.containsMouse ? PTheme.rowHover : "transparent"
        Row {
            x: 9
            anchors.verticalCenter: parent.verticalCenter
            spacing: 9
            PIcon { name: "gear"; size: 17; color: PTheme.textSecondary; anchors.verticalCenter: parent.verticalCenter }
            Text {
                font.family: PTheme.fontFamily
                text: qsTr("Settings")
                font.pixelSize: PTheme.fontBody + 1
                color: PTheme.textSecondary
                anchors.verticalCenter: parent.verticalCenter
            }
            // A new version is there (more in Settings and on the home page).
            Rectangle {
                visible: Updates.showUpdate
                width: 7; height: 7; radius: 3.5
                color: PTheme.accent
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        Text {
            font.family: PTheme.fontFamily
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: "v" + AppVersion
            font.pixelSize: PTheme.fontSmall
            color: PTheme.textTertiary
        }
        MouseArea {
            id: settingsMouse
            anchors.fill: parent
            hoverEnabled: true
            onClicked: sidebar.settingsRequested()
        }
    }

    Menu {
        id: groupMenu
        property string group
        property int groupCount: 0
        PMenuItem { iconName: "pencil"; text: qsTr("Rename"); onTriggered: sidebar.renaming = groupMenu.group }
        PMenuItem {
            iconName: "trash"
            text: qsTr("Delete Group…")
            onTriggered: {
                if (groupMenu.groupCount === 0) { sidebar.deleteGroup(groupMenu.group); return }
                deleteGroupConfirm.group = groupMenu.group
                deleteGroupConfirm.groupCount = groupMenu.groupCount
                deleteGroupConfirm.open()
            }
        }
    }
    function deleteGroup(name) {
        if (selection === "group:" + name) selected("all")
        Store.removeGroup(name)
    }
    PDialog {
        id: deleteGroupConfirm
        property string group
        property int groupCount: 0
        text: qsTr("Delete the group “%1”?").arg(group)
        informativeText: groupCount === 1 ? qsTr("Its connection is kept, without a group.")
                                          : qsTr("Its %1 connections are kept, without a group.").arg(groupCount)
        confirmText: qsTr("Delete Group")
        onAccepted: sidebar.deleteGroup(group)
    }

    // A section's title. Click it (or Return / Space, or ← and →) to fold
    // the section up or open it again. Folded, it says how many it holds.
    component SectionHeader: Item {
        id: header
        property string section
        property string title
        property int foldedCount: -1
        property bool liveDot: false
        readonly property bool collapsed: Prefs.collapsedSections.indexOf(section) >= 0
        readonly property bool hovered: headerHover.hovered
        function toggle() { Prefs.setSectionCollapsed(section, !collapsed) }

        width: parent ? parent.width : 200
        height: 34
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: title.charAt(0) + title.slice(1).toLowerCase()
        Accessible.description: collapsed ? qsTr("Folded up. Press to show.") : qsTr("Press to fold up.")
        Accessible.expandable: true
        Accessible.expanded: !collapsed
        Accessible.onPressAction: toggle()
        Accessible.onToggleAction: toggle()
        Keys.onReturnPressed: toggle()
        Keys.onSpacePressed: toggle()
        Keys.onLeftPressed: Prefs.setSectionCollapsed(section, true)
        Keys.onRightPressed: Prefs.setSectionCollapsed(section, false)

        HoverHandler { id: headerHover }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: header.toggle()
        }
        FocusRing { shown: header.activeFocus; gap: 0 }
        ToolTip.visible: headerHover.hovered
        ToolTip.delay: 900
        ToolTip.text: header.collapsed ? qsTr("Show") : qsTr("Fold up")

        Row {
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 5
            x: 4
            spacing: 5
            PIcon {
                name: "chevron"
                size: 11
                rotation: header.collapsed ? 0 : 90
                Behavior on rotation { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                color: headerHover.hovered || header.activeFocus ? PTheme.textSecondary : PTheme.textTertiary
                anchors.verticalCenter: parent.verticalCenter
            }
            Rectangle {
                visible: header.liveDot
                width: 7; height: 7; radius: 3.5
                color: PTheme.success
                anchors.verticalCenter: parent.verticalCenter
                SequentialAnimation on opacity {
                    loops: Animation.Infinite
                    running: header.liveDot && header.visible
                    NumberAnimation { to: 0.35; duration: 900; easing.type: Easing.InOutSine }
                    NumberAnimation { to: 1; duration: 900; easing.type: Easing.InOutSine }
                }
            }
            Text {
                font.family: PTheme.fontFamily
                text: header.title
                font.pixelSize: PTheme.fontSmall
                font.weight: Font.DemiBold
                font.letterSpacing: 0.8
                color: headerHover.hovered || header.activeFocus ? PTheme.textSecondary : PTheme.textTertiary
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                visible: header.collapsed && header.foldedCount > 0
                text: header.foldedCount
                font.pixelSize: PTheme.fontSmall
                font.family: PTheme.monoFamily
                color: PTheme.textTertiary
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }

    // The items under a SectionHeader; slides shut when it's folded up.
    component Fold: Item {
        id: fold
        property bool collapsed: false
        default property alias content: inner.data
        width: parent ? parent.width : 200
        height: collapsed ? 0 : inner.implicitHeight
        visible: height > 0
        clip: true
        Behavior on height { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        Column {
            id: inner
            width: parent.width
            spacing: 1
        }
    }

    // One live session: small screen picture, name, state, and a close button
    component LiveItem: Rectangle {
        id: live
        required property string sessionId
        required property string connectionId
        required property string name
        required property string status
        required property string host
        readonly property bool isSelected: sidebar.selection === "session:" + sessionId
        readonly property bool isBeside: sidebar.besideSessionId === sessionId
        readonly property color stateColor: status === "connected" ? PTheme.success
                                          : (status === "failed" || status === "unsupported" || status === "closed") ? PTheme.danger
                                          : PTheme.warning

        width: parent ? parent.width : 200
        height: 50
        radius: PTheme.radius
        color: isSelected ? PTheme.sidebarSelected : ((isBeside || liveMouse.containsMouse) ? Qt.alpha(PTheme.sidebarSelected, 0.55) : "transparent")

        Rectangle {
            id: thumb
            x: 6
            anchors.verticalCenter: parent.verticalCenter
            width: 56; height: 36
            radius: 5
            color: PTheme.screen
            border.color: live.isSelected ? PTheme.accent : live.isBeside ? Qt.alpha(PTheme.accent, 0.5) : PTheme.border
            border.width: live.isSelected || live.isBeside ? 1.5 : 1
            clip: true
            Image {
                anchors.fill: parent
                anchors.margins: 1.5
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: false
                source: live.status === "connected" ? "image://preview/" + live.connectionId + "?t=" + sidebar.tick : ""
                visible: status === Image.Ready
            }
            PIcon {
                anchors.centerIn: parent
                visible: live.status !== "connected"
                name: "vnc"
                size: 16
                color: live.stateColor
            }
        }
        Column {
            anchors.left: thumb.right
            anchors.leftMargin: 9
            anchors.right: closeButton.left
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Text {
                font.family: PTheme.fontFamily
                width: parent.width
                text: live.name
                elide: Text.ElideRight
                font.pixelSize: PTheme.fontBody
                font.weight: live.isSelected ? Font.DemiBold : Font.Medium
                color: PTheme.text
            }
            Row {
                spacing: 5
                Rectangle {
                    width: 6; height: 6; radius: 3
                    color: live.stateColor
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    font.family: PTheme.fontFamily
                    text: live.status === "connected" ? qsTr("Connected")
                        : live.status === "connecting" ? qsTr("Connecting…")
                        : live.status === "authenticating" ? qsTr("Waiting for sign-in")
                        : live.status === "unsupported" ? qsTr("Coming soon")
                        : live.status === "closed" ? qsTr("Disconnected") : qsTr("Failed")
                    font.pixelSize: PTheme.fontSmall
                    color: PTheme.textSecondary
                }
            }
        }
        MouseArea {
            id: liveMouse
            anchors.fill: parent
            hoverEnabled: true
            onClicked: sidebar.selected("session:" + live.sessionId)
        }
        Rectangle {
            id: closeButton
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            width: 22; height: 22; radius: 11
            visible: liveMouse.containsMouse || closeMouse.containsMouse
            color: closeMouse.containsMouse ? PTheme.rowHover : "transparent"
            PIcon { anchors.centerIn: parent; name: "close"; size: 13; color: PTheme.textSecondary }
            MouseArea {
                id: closeMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: Sessions.close(live.sessionId)
            }
            ToolTip.visible: closeMouse.containsMouse
            ToolTip.delay: 500
            ToolTip.text: qsTr("Disconnect")
        }
    }
}
