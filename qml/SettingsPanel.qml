import QtQuick
import QtQuick.Controls.Basic

// Settings: appearance, screen previews and about.
Popup {
    id: panel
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
                // Accent colour
                Row {
                    id: accents
                    width: parent.width
                    spacing: 8
                    topPadding: 4
                    Repeater {
                        model: [{ k: "green", t: qsTr("Phosphor green"), d: "#2BD3A2", l: "#0E9873" },
                                { k: "amber", t: qsTr("Amber"), d: "#FFB000", l: "#A35C00" }]
                        Rectangle {
                            id: accentTile
                            required property var modelData
                            readonly property bool on: Prefs.accent === modelData.k
                            width: (accents.width - 8) / 2
                            height: 36
                            radius: PTheme.radius
                            color: PTheme.surfaceRaised
                            border.color: on ? PTheme.accent : PTheme.border
                            border.width: on ? 2 : 1
                            Row {
                                anchors.centerIn: parent
                                spacing: 8
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 14; height: 14; radius: 7
                                    color: PTheme.dark ? accentTile.modelData.d : accentTile.modelData.l
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: accentTile.modelData.t
                                    font.pixelSize: PTheme.fontBody
                                    font.weight: accentTile.on ? Font.DemiBold : Font.Normal
                                    color: accentTile.on ? PTheme.accent : PTheme.text
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Prefs.accent = accentTile.modelData.k
                            }
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: modelData.t
                            Accessible.checked: on
                            Accessible.onPressAction: Prefs.accent = modelData.k
                            Accessible.onToggleAction: Prefs.accent = modelData.k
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
                        checked: Prefs.savePreviews
                        onToggled: Prefs.savePreviews = checked
                        indicator: Rectangle {
                            implicitWidth: 38; implicitHeight: 22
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
                        text: qsTr("Free, open-source remote desktop for VNC, RDP and SSH. GNU GPL v3. Built with Qt, libvncclient, FreeRDP and libssh.")
                        font.pixelSize: PTheme.fontSmall + 1
                        color: PTheme.textSecondary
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
