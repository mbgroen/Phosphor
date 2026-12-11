import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

// Settings: appearance, moving connections, screen previews and about.
Popup {
    id: panel
    signal importRequested()
    signal exportRequested()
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

        Column {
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
                    Switch {
                        id: toggle
                        anchors.right: parent.right
                        anchors.top: parent.top
                        // Only the drawn switch, no padding around it, so it
                        // ends exactly at the right edge like the text above.
                        padding: 0
                        spacing: 0
                        width: 38
                        height: 22
                        checked: Prefs.savePreviews
                        onToggled: Prefs.savePreviews = checked
                        indicator: Rectangle {
                            x: 0; y: 0
                            width: 38; height: 22
                            radius: 11
                            color: toggle.checked ? PTheme.accent : PTheme.borderStrong
                            Rectangle {
                                x: toggle.checked ? parent.width - width - 3 : 3
                                anchors.verticalCenter: parent.verticalCenter
                                width: 16; height: 16; radius: 8
                                color: "#FFFFFF"
                                Behavior on x { NumberAnimation { duration: 120 } }
                            }
                        }
                        contentItem: null
                    }
                }
                PButton {
                    kind: "link"
                    text: qsTr("Remove saved pictures")
                    onClicked: Store.clearPreviews()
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

    component Label2: Text {
        font.pixelSize: PTheme.fontBody
        font.weight: Font.DemiBold
        color: PTheme.text
    }
}
