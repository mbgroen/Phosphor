import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

// Settings: appearance, moving connections, screen previews, updates and about.
Popup {
    id: panel
    signal importRequested()
    signal exportRequested()
    property bool advanced: false
    modal: true
    dim: true
    anchors.centerIn: Overlay.overlay
    width: 440
    padding: 0
    background: Rectangle { radius: PTheme.radiusLarge; color: PTheme.window; border.color: PTheme.border }

    contentItem: Column {
        spacing: 0

        Item {
            width: parent.width
            height: 56
            Text {
                x: 22
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Settings")
                font.pixelSize: PTheme.fontTitle
                font.weight: Font.Bold
                color: PTheme.text
            }
            Rectangle {
                anchors.right: parent.right
                anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                width: 28; height: 28; radius: 14
                color: closeMouse.containsMouse ? PTheme.rowHover : "transparent"
                PIcon { anchors.centerIn: parent; name: "close"; size: 14; color: PTheme.textSecondary }
                MouseArea { id: closeMouse; anchors.fill: parent; hoverEnabled: true; onClicked: panel.close() }
            }
        }
        Rectangle { width: parent.width; height: 1; color: PTheme.border }

        // Scrolls when the window is too short for all of it.
        Flickable {
            id: scroller
            width: parent.width
            height: Math.min(body.implicitHeight, (Overlay.overlay ? Overlay.overlay.height : 800) - 57 - 40)
            contentWidth: width
            contentHeight: body.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}

            Column {
                id: body
                x: 22
                width: parent.width - 44
                topPadding: 18
                bottomPadding: 20
                spacing: 18

                // Appearance
                Column {
                    width: parent.width
                    spacing: 8
                    Label2 { text: qsTr("Appearance") }
                    Row {
                        id: modes
                        width: parent.width
                        spacing: 8
                        Repeater {
                            model: [{ k: "system", t: qsTr("System") }, { k: "light", t: qsTr("Light") }, { k: "dark", t: qsTr("Dark") }]
                            Rectangle {
                                id: modeTile
                                required property var modelData
                                readonly property bool on: Prefs.mode === modelData.k
                                width: (modes.width - 16) / 3
                                height: 74
                                radius: PTheme.radius
                                color: PTheme.surfaceRaised
                                border.color: on ? PTheme.accent : PTheme.border
                                border.width: on ? 2 : 1
                                // Tiny window sketch in that mode
                                Rectangle {
                                    x: 10; y: 10
                                    width: parent.width - 20; height: 34
                                    radius: 5
                                    gradient: modeTile.modelData.k === "system" ? sysGrad : null
                                    color: modeTile.modelData.k === "dark" ? "#121618" : "#F4F7F6"
                                    border.color: PTheme.border
                                    Rectangle { x: 5; y: 5; width: 14; height: parent.height - 10; radius: 2; color: modeTile.modelData.k === "dark" ? "#0D1012" : "#E0E7E4" }
                                    Rectangle { x: 24; y: 7; width: parent.width - 32; height: 5; radius: 2; color: PTheme.glow; opacity: 0.9 }
                                    Rectangle { x: 24; y: 16; width: (parent.width - 32) * 0.6; height: 4; radius: 2; color: modeTile.modelData.k === "dark" ? "#364346" : "#C4D0CC" }
                                }
                                Text {
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 8
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modeTile.modelData.t
                                    font.pixelSize: PTheme.fontBody
                                    font.weight: modeTile.on ? Font.DemiBold : Font.Normal
                                    color: modeTile.on ? PTheme.accent : PTheme.text
                                }
                                MouseArea { anchors.fill: parent; onClicked: Prefs.mode = modeTile.modelData.k }
                            }
                        }
                    }
                    Gradient {
                        id: sysGrad
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#F4F7F6" }
                        GradientStop { position: 0.5; color: "#F4F7F6" }
                        GradientStop { position: 0.501; color: "#121618" }
                        GradientStop { position: 1.0; color: "#121618" }
                    }
                }

                // Moving connections to another computer
                Column {
                    width: parent.width
                    spacing: 6
                    Label2 { text: qsTr("Connections") }
                    Text {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: qsTr("Copy connections to another computer, or share them: export them to a file, then import it there. Passwords are left out unless you protect them with a password.")
                        font.pixelSize: PTheme.fontBody
                        color: PTheme.textSecondary
                    }
                    Row {
                        topPadding: 4
                        spacing: 8
                        PButton { iconName: "upload"; text: qsTr("Export…"); enabled: Store.count > 0; onClicked: panel.exportRequested() }
                        PButton { iconName: "download"; text: qsTr("Import…"); onClicked: panel.importRequested() }
                    }

                    // Or keep them the same everywhere, through a shared folder.
                    Text {
                        width: parent.width
                        topPadding: 8
                        wrapMode: Text.WordWrap
                        textFormat: Text.StyledText
                        text: Sync.enabled
                              ? qsTr("Kept in sync with your other computers through <b>%1</b>. Passwords stay on each computer.").arg(Sync.folderName)
                              : qsTr("Or keep them the same on all your computers, through a folder they share, such as iCloud Drive or Dropbox. Passwords stay on each computer.")
                        font.pixelSize: PTheme.fontBody
                        color: PTheme.textSecondary
                    }
                    Text {
                        width: parent.width
                        visible: Sync.enabled && Sync.status !== ""
                        wrapMode: Text.WordWrap
                        text: Sync.status
                        font.pixelSize: PTheme.fontSmall + 1
                        color: Sync.problem ? PTheme.danger : PTheme.textTertiary
                    }
                    Row {
                        spacing: 14
                        PButton {
                            visible: !Sync.enabled
                            kind: "link"
                            text: qsTr("Keep in sync through a folder…")
                            onClicked: syncFolderDialog.open()
                        }
                        PButton {
                            visible: Sync.enabled
                            kind: "link"
                            text: qsTr("Sync now")
                            onClicked: Sync.syncNow()
                        }
                        PButton {
                            visible: Sync.enabled
                            kind: "link"
                            text: qsTr("Stop syncing")
                            onClicked: Sync.stop()
                        }
                    }
                    FolderDialog {
                        id: syncFolderDialog
                        title: qsTr("Choose a folder your computers share")
                        onAccepted: Sync.start(selectedFolder)
                    }
                }

                // Previews
                Column {
                    width: parent.width
                    spacing: 6
                    Label2 { text: qsTr("Screen previews") }
                    Item {
                        width: parent.width
                        height: Math.max(previewText.implicitHeight, 24)
                        Text {
                            id: previewText
                            width: parent.width - toggle.width - 16
                            wrapMode: Text.WordWrap
                            text: qsTr("Keep a small picture of each remote screen when a session ends, so you can recognise your connections at a glance. Pictures stay on this computer.")
                            font.pixelSize: PTheme.fontBody
                            color: PTheme.textSecondary
                        }
                        PSwitch {
                            id: toggle
                            anchors.right: parent.right
                            anchors.top: parent.top
                            checked: Prefs.savePreviews
                            onToggled: Prefs.savePreviews = checked
                        }
                    }
                    PButton {
                        kind: "link"
                        text: qsTr("Remove saved pictures")
                        onClicked: Store.clearPreviews()
                    }
                }

                // Updates
                Column {
                    width: parent.width
                    spacing: 6
                    Label2 { text: qsTr("Updates") }
                    Item {
                        width: parent.width
                        height: Math.max(updateText.implicitHeight, 24)
                        Text {
                            id: updateText
                            width: parent.width - updateToggle.width - 16
                            wrapMode: Text.WordWrap
                            text: Updates.canInstall
                                  ? qsTr("Check for new versions once a day, download them in the background and install them when Phosphor quits. Only GitHub is asked; nothing about you or your connections is sent.")
                                  : qsTr("Check for new versions once a day and say when there's one. Only GitHub is asked; nothing about you or your connections is sent.")
                            font.pixelSize: PTheme.fontBody
                            color: PTheme.textSecondary
                        }
                        PSwitch {
                            id: updateToggle
                            anchors.right: parent.right
                            anchors.top: parent.top
                            checked: Updates.autoCheck
                            onToggled: Updates.autoCheck = checked
                        }
                    }
                    Row {
                        spacing: 12
                        PButton {
                            text: qsTr("Check Now")
                            enabled: Updates.state !== "checking" && Updates.state !== "downloading"
                            onClicked: Updates.checkNow()
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: panel.width - 44 - 12 - 110
                            elide: Text.ElideRight
                            font.pixelSize: PTheme.fontSmall + 1
                            color: Updates.state === "failed" ? PTheme.danger : PTheme.textSecondary
                            text: {
                                switch (Updates.state) {
                                case "checking": return qsTr("Checking…")
                                case "downloading": return qsTr("Downloading %1… %2%").arg(Updates.latestVersion).arg(Math.round(Updates.progress * 100))
                                case "ready": return qsTr("Phosphor %1 is ready: it's installed when you quit.").arg(Updates.latestVersion)
                                case "available": return Updates.error !== "" ? Updates.error : qsTr("Phosphor %1 is available.").arg(Updates.latestVersion)
                                case "upToDate": return qsTr("Phosphor %1 is up to date.").arg(AppVersion)
                                case "failed": return Updates.error
                                default: return Updates.lastChecked !== "" ? qsTr("Last checked %1").arg(Updates.lastChecked) : ""
                                }
                            }
                        }
                    }
                    PButton {
                        visible: Updates.state === "available" || Updates.state === "ready"
                        kind: "link"
                        text: qsTr("What's new in %1").arg(Updates.latestVersion)
                        onClicked: Qt.openUrlExternally(Updates.releasePage)
                    }
                }

                // Advanced: moving around a zoomed-in remote screen
                Column {
                    width: parent.width
                    spacing: 10
                    // Disclosure: a chevron icon (the same in every font) that turns.
                    Item {
                        id: advancedToggle
                        width: advRow.implicitWidth + 8
                        height: 24
                        activeFocusOnTab: true
                        function toggle() {
                            panel.advanced = !panel.advanced
                            // Bring the settings that just opened into view.
                            if (panel.advanced) Qt.callLater(() => scroller.contentY = Math.max(0, scroller.contentHeight - scroller.height))
                        }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Advanced")
                        Accessible.checkable: true
                        Accessible.checked: panel.advanced
                        Accessible.onPressAction: toggle()
                        Keys.onReturnPressed: toggle()
                        Keys.onSpacePressed: toggle()
                        FocusRing { shown: advancedToggle.activeFocus; gap: 0; cornerRadius: 4 }
                        Row {
                            id: advRow
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 4
                            PIcon {
                                name: "chevron"
                                size: 14
                                color: PTheme.accent
                                rotation: panel.advanced ? 90 : 0
                                Behavior on rotation { NumberAnimation { duration: 120 } }
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: qsTr("Advanced")
                                font.pixelSize: PTheme.fontBody
                                color: PTheme.accent
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: advancedToggle.toggle() }
                    }
                    Text {
                        visible: panel.advanced
                        text: qsTr("Zoomed-in sessions")
                        font.pixelSize: PTheme.fontBody
                        font.weight: Font.DemiBold
                        color: PTheme.textSecondary
                    }
                    SwitchRow {
                        visible: panel.advanced
                        title: qsTr("Pan at window edges")
                        detail: qsTr("When you've zoomed in, rest the pointer near an edge of the window to slide the view that way.")
                        checked: Prefs.panAtEdges
                        onToggled: (on) => Prefs.panAtEdges = on
                    }
                    SwitchRow {
                        visible: panel.advanced
                        title: qsTr("Show overview map")
                        detail: qsTr("When you've zoomed in, show a small map of the whole remote screen in a corner. Drag in it to move around.")
                        checked: Prefs.showOverview
                        onToggled: (on) => Prefs.showOverview = on
                    }
                }

                Rectangle { width: parent.width; height: 1; color: PTheme.border }

                // About
                Row {
                    width: parent.width
                    spacing: 14
                    Image {
                        source: Qt.resolvedUrl("icons/app.svg")
                        sourceSize: Qt.size(48, 48)
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Column {
                        width: parent.width - 62
                        spacing: 3
                        anchors.verticalCenter: parent.verticalCenter
                        Text {
                            text: "Phosphor " + AppVersion
                            font.pixelSize: PTheme.fontLarge
                            font.weight: Font.Bold
                            color: PTheme.text
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: qsTr("Free, open-source remote desktop for VNC, RDP, SPICE, SSH and serial. GNU GPL v3. Built with Qt, FreeRDP, libvncclient, spice-gtk and libssh.")
                            font.pixelSize: PTheme.fontSmall + 1
                            color: PTheme.textSecondary
                        }
                        PButton {
                            kind: "link"
                            text: qsTr("Support Phosphor on GitHub Sponsors")
                            onClicked: Qt.openUrlExternally("https://github.com/sponsors/mbgroen")
                        }
                    }
                }
            }
        }
    }

    // Only the drawn switch, no padding around it, so it ends exactly at
    // the right edge like the text beside it.
    component PSwitch: Switch {
        id: sw
        padding: 0
        spacing: 0
        width: 38
        height: 22
        indicator: Rectangle {
            x: 0; y: 0
            width: 38; height: 22
            radius: 11
            color: sw.checked ? PTheme.accent : PTheme.borderStrong
            Rectangle {
                x: sw.checked ? parent.width - width - 3 : 3
                anchors.verticalCenter: parent.verticalCenter
                width: 16; height: 16; radius: 8
                color: "#FFFFFF"
                Behavior on x { NumberAnimation { duration: 120 } }
            }
        }
        contentItem: null
    }

    // A setting with a title, a line about it and a switch on the right.
    component SwitchRow: Item {
        id: row
        property string title
        property string detail
        property bool checked
        signal toggled(bool on)
        width: parent ? parent.width : 0
        height: Math.max(rowText.implicitHeight, 24)
        Column {
            id: rowText
            width: parent.width - rowSwitch.width - 16
            spacing: 2
            Text {
                text: row.title
                font.pixelSize: PTheme.fontBody
                color: PTheme.text
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: row.detail
                font.pixelSize: PTheme.fontSmall + 1
                color: PTheme.textSecondary
            }
        }
        PSwitch {
            id: rowSwitch
            anchors.right: parent.right
            anchors.top: parent.top
            checked: row.checked
            onToggled: row.toggled(checked)
            Accessible.name: row.title
        }
    }

    component Label2: Text {
        font.pixelSize: PTheme.fontBody
        font.weight: Font.DemiBold
        color: PTheme.text
    }
}
