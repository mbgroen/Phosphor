import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

// Past sessions as a timeline, grouped by day.
Rectangle {
    id: page
    color: PTheme.window
    signal openSession(string sessionId)

    Item {
        id: top
        x: 28
        y: 22
        width: parent.width - 56
        height: 58
        Column {
            spacing: 4
            Text {
                font.family: PTheme.fontFamily
                text: qsTr("Session log")
                font.pixelSize: PTheme.fontDisplay
                font.weight: Font.Bold
                color: PTheme.text
            }
            Text {
                font.family: PTheme.fontFamily
                text: History.summary
                font.pixelSize: PTheme.fontBody
                color: PTheme.textSecondary
            }
        }
        PButton {
            anchors.right: parent.right
            anchors.top: parent.top
            text: qsTr("Clear log")
            iconName: "trash"
            enabled: History.count > 0
            onClicked: clearConfirm.open()
        }
    }

    ListView {
        id: list
        anchors.top: top.bottom
        anchors.topMargin: 10
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 28
        anchors.rightMargin: 28
        clip: true
        model: History
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        section.property: "day"
        section.delegate: Item {
            required property string section
            width: list.width
            height: 40
            Text {
                font.family: PTheme.fontFamily
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                text: parent.section
                font.pixelSize: PTheme.fontSmall
                font.weight: Font.DemiBold
                font.letterSpacing: 0.8
                font.capitalization: Font.AllUppercase
                color: PTheme.textTertiary
            }
        }

        delegate: Item {
            id: entry
            required property int index
            required property string connectionId
            required property string name
            required property string server
            required property string proto
            required property string time
            required property string duration
            required property string outcome
            required property string outcomeText
            required property string detail
            readonly property bool ok: outcome === "completed"
            readonly property bool active: outcome === "active"
            readonly property color tone: active ? PTheme.accent : (ok ? PTheme.success : PTheme.warning)
            width: list.width
            height: 56

            // Timeline rail
            Rectangle {
                x: 49
                width: 2
                height: parent.height
                color: PTheme.border
            }
            Text {
                width: 38
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: Text.AlignRight
                text: entry.time
                font.pixelSize: PTheme.fontSmall + 1
                font.family: PTheme.monoFamily
                color: PTheme.textTertiary
            }
            Rectangle {
                x: 45
                anchors.verticalCenter: parent.verticalCenter
                width: 10; height: 10; radius: 5
                color: PTheme.window
                border.width: 2.5
                border.color: entry.tone
            }

            Rectangle {
                id: bubble
                x: 66
                width: parent.width - 66
                height: 46
                anchors.verticalCenter: parent.verticalCenter
                radius: PTheme.radius
                color: rowMouse.containsMouse ? PTheme.rowHover : PTheme.card
                border.color: PTheme.border

                MouseArea { id: rowMouse; anchors.fill: parent; hoverEnabled: true }

                Rectangle {
                    id: glyph
                    x: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28; height: 28; radius: 7
                    color: Qt.alpha(PTheme.protoColor(entry.proto), 0.12)
                    PIcon { anchors.centerIn: parent; name: PTheme.protoIcon(entry.proto); size: 16; color: PTheme.protoColor(entry.proto) }
                }
                Column {
                    anchors.left: glyph.right
                    anchors.leftMargin: 10
                    anchors.right: outcomeBadge.left
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 1
                    Text {
                        font.family: PTheme.fontFamily
                        width: parent.width
                        text: entry.name
                        elide: Text.ElideRight
                        font.pixelSize: PTheme.fontBody + 1
                        font.weight: Font.DemiBold
                        color: PTheme.text
                    }
                    Text {
                        width: parent.width
                        text: entry.server + "  ·  " + entry.proto.toUpperCase() + (entry.duration !== "—" ? "  ·  " + entry.duration : "")
                        elide: Text.ElideRight
                        font.pixelSize: PTheme.fontSmall + 1
                        font.family: PTheme.monoFamily
                        color: PTheme.textSecondary
                    }
                }
                Rectangle {
                    id: outcomeBadge
                    anchors.right: again.visible ? again.left : parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: badgeText.implicitWidth + 16
                    height: 22
                    radius: 11
                    color: Qt.alpha(entry.tone, 0.13)
                    Text {
                        font.family: PTheme.fontFamily
                        id: badgeText
                        anchors.centerIn: parent
                        text: entry.outcomeText
                        font.pixelSize: PTheme.fontSmall + 1
                        font.weight: Font.Medium
                        color: entry.tone
                    }
                    ToolTip.visible: tipMouse.containsMouse && entry.detail !== ""
                    ToolTip.text: entry.detail
                    MouseArea { id: tipMouse; anchors.fill: parent; hoverEnabled: true }
                }
                PButton {
                    id: again
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    visible: (rowMouse.containsMouse || hovered) && entry.connectionId !== "" && Store.get(entry.connectionId).id !== undefined
                    kind: "primary"
                    text: qsTr("Connect again")
                    onClicked: {
                        const sid = Sessions.open(entry.connectionId)
                        if (sid) page.openSession(sid)
                    }
                }
            }
        }

        Column {
            visible: list.count === 0
            anchors.centerIn: parent
            spacing: 10
            PIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "history"; size: 34; color: PTheme.textTertiary }
            Text {
                font.family: PTheme.fontFamily
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("No sessions yet")
                font.pixelSize: PTheme.fontLarge + 1
                font.weight: Font.DemiBold
                color: PTheme.text
            }
            Text {
                font.family: PTheme.fontFamily
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Every connection you make is logged here: when, how long and how it ended.")
                font.pixelSize: PTheme.fontBody + 1
                color: PTheme.textSecondary
            }
        }
    }

    PDialog {
        id: clearConfirm
        text: qsTr("Clear the session log?")
        informativeText: qsTr("This removes the list of past sessions. Your saved connections stay.")
        confirmText: qsTr("Clear")
        destructive: true
        onAccepted: History.clear()
    }
}
