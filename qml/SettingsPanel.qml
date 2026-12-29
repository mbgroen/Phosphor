import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import "Themes.js" as Themes

// Settings: theme and appearance, moving connections, screen previews, updates and about.
Popup {
    id: panel
    modal: true
    dim: true
    anchors.centerIn: Overlay.overlay
    width: 480
    padding: 0
    background: Rectangle { radius: PTheme.radiusLarge; color: PTheme.window; border.color: PTheme.border }

    contentItem: Column {
        spacing: 0

        Item {
            width: parent.width
            height: 56
            Text {
                font.family: PTheme.fontFamily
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
                topPadding: 14
                bottomPadding: 16
                spacing: 14

                // Appearance: the theme, and light or dark. Kept short, so the
                // whole panel still fits on a laptop screen.
                Column {
                    width: parent.width
                    spacing: 8
                    Label2 { text: qsTr("Appearance") }
                    Row {
                        id: themeRow
                        width: parent.width
                        spacing: 6
                        Repeater {
                            id: themeTiles
                            model: Themes.swatches(PTheme.dark)
                            Rectangle {
                                id: themeTile
                                required property var modelData
                                readonly property bool on: PTheme.themeId === modelData.id
                                width: (themeRow.width - (themeTiles.count - 1) * themeRow.spacing) / themeTiles.count
                                height: 54
                                radius: PTheme.radius
                                color: tileMouse.containsMouse && !on ? PTheme.rowHover : PTheme.surfaceRaised
                                border.color: on ? PTheme.accent : PTheme.border
                                border.width: on ? 2 : 1
                                activeFocusOnTab: true
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: modelData.name
                                Accessible.checked: on
                                Accessible.onPressAction: Prefs.theme = modelData.id
                                Keys.onSpacePressed: Prefs.theme = modelData.id
                                Keys.onReturnPressed: Prefs.theme = modelData.id
                                FocusRing { shown: themeTile.activeFocus; gap: 1 }
                                // Tiny window in that theme's colours
                                Rectangle {
                                    x: 6; y: 6
                                    width: parent.width - 12; height: 24
                                    radius: 4
                                    color: themeTile.modelData.window
                                    border.color: Qt.alpha(PTheme.text, 0.12)
                                    clip: true
                                    Rectangle { x: 1; y: 1; width: 11; height: parent.height - 2; radius: 3; color: themeTile.modelData.sidebar }
                                    Rectangle { x: 3; y: 5; width: 7; height: 3; radius: 1.5; color: themeTile.modelData.accent }
                                    Rectangle { x: 15; y: 4; width: (parent.width - 21) / 2; height: parent.height - 8; radius: 2; color: themeTile.modelData.screen
                                        Rectangle { anchors.centerIn: parent; width: 5; height: 5; radius: 2.5; color: themeTile.modelData.glow } }
                                    Rectangle { x: 18 + (parent.width - 21) / 2; y: 4; width: (parent.width - 21) / 2; height: parent.height - 8; radius: 2; color: themeTile.modelData.screen }
                                }
                                Text {
                                    font.family: PTheme.fontFamily
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 5
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: parent.width - 6
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                    text: themeTile.modelData.name
                                    font.pixelSize: PTheme.fontSmall
                                    font.weight: themeTile.on ? Font.DemiBold : Font.Normal
                                    color: themeTile.on ? PTheme.accentText : PTheme.text
                                }
                                MouseArea { id: tileMouse; anchors.fill: parent; hoverEnabled: true; onClicked: Prefs.theme = themeTile.modelData.id }
                            }
                        }
                    }
                    // System / Light / Dark, as a slim switch
                    Rectangle {
                        id: modes
                        width: parent.width
                        height: 30
                        radius: PTheme.radius
                        color: PTheme.surface
                        border.color: PTheme.border
                        Row {
                            anchors.fill: parent
                            anchors.margins: 2
                            Repeater {
                                model: [{ k: "system", t: qsTr("System") }, { k: "light", t: qsTr("Light") }, { k: "dark", t: qsTr("Dark") }]
                                Rectangle {
                                    id: modeSeg
                                    required property var modelData
                                    readonly property bool on: Prefs.mode === modelData.k
                                    width: (modes.width - 4) / 3
                                    height: modes.height - 4
                                    radius: PTheme.radius - 2
                                    color: on ? PTheme.surfaceRaised : (segMouse.containsMouse ? PTheme.rowHover : "transparent")
                                    border.color: on ? PTheme.border : "transparent"
                                    activeFocusOnTab: true
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: modelData.t
                                    Accessible.checked: on
                                    Accessible.onPressAction: Prefs.mode = modelData.k
                                    Keys.onSpacePressed: Prefs.mode = modelData.k
                                    Keys.onReturnPressed: Prefs.mode = modelData.k
                                    FocusRing { shown: modeSeg.activeFocus; gap: 0 }
                                    Text {
                                        font.family: PTheme.fontFamily
                                        anchors.centerIn: parent
                                        text: modeSeg.modelData.t
                                        font.pixelSize: PTheme.fontBody
                                        font.weight: modeSeg.on ? Font.DemiBold : Font.Normal
                                        color: modeSeg.on ? PTheme.accentText : PTheme.textSecondary
                                    }
                                    MouseArea { id: segMouse; anchors.fill: parent; hoverEnabled: true; onClicked: Prefs.mode = modeSeg.modelData.k }
                                }
                            }
                        }
                    }
                }

                // Connections on more than one computer
                Column {
                    width: parent.width
                    spacing: 6
                    Label2 { text: qsTr("Connections") }
                    // Keep them the same everywhere, through a shared folder.
                    Text {
                        font.family: PTheme.fontFamily
                        width: parent.width
                        wrapMode: Text.WordWrap
                        textFormat: Text.StyledText
                        text: Sync.enabled
                              ? qsTr("Kept in sync with your other computers through <b>%1</b>. Passwords stay on each computer.").arg(Sync.folderName)
                              : qsTr("Keep your connections the same on all your computers, through a folder they share, such as iCloud Drive or Dropbox. Passwords stay on each computer.")
                        font.pixelSize: PTheme.fontBody
                        color: PTheme.textSecondary
                    }
                    Text {
                        font.family: PTheme.fontFamily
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
                            font.family: PTheme.fontFamily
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
                            font.family: PTheme.fontFamily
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
                            font.family: PTheme.fontFamily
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
                    // Only when there's something to install and restarting
                    // wouldn't end a session (as on the home page).
                    Row {
                        visible: Updates.state === "ready" && Sessions.count === 0
                        width: parent.width
                        spacing: 12
                        PButton {
                            id: restartButton
                            kind: "primary"
                            text: qsTr("Restart to Update")
                            onClicked: Updates.restartToUpdate()
                        }
                        Text {
                            font.family: PTheme.fontFamily
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - restartButton.width - parent.spacing
                            wrapMode: Text.WordWrap
                            text: qsTr("Quits Phosphor, installs %1 and opens it again.").arg(Updates.latestVersion)
                            font.pixelSize: PTheme.fontSmall + 1
                            color: PTheme.textSecondary
                        }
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
                            font.family: PTheme.fontFamily
                            text: "Phosphor " + AppVersion
                            font.pixelSize: PTheme.fontLarge
                            font.weight: Font.Bold
                            color: PTheme.text
                        }
                        Text {
                            font.family: PTheme.fontFamily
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

    // A section heading.
    component Label2: Text {
        font.family: PTheme.fontFamily
        font.pixelSize: PTheme.fontBody
        font.weight: Font.DemiBold
        color: PTheme.text
    }
}
