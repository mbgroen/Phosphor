import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

Rectangle {
    id: page
    color: PTheme.window

    readonly property var columns: [
        { title: qsTr("Connection"), w: 0.28 },
        { title: qsTr("Started"), w: 0.22 },
        { title: qsTr("Duration"), w: 0.14 },
        { title: qsTr("Outcome"), w: 0.24 },
        { title: qsTr("Protocol"), w: 0.12 },
    ]

    Rectangle {
        id: top
        width: parent.width
        height: 96
        color: PTheme.surface
        HeroCard {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 20
            iconName: "history"
            title: qsTr("Session history")
            subtitle: History.summary
            PButton {
                text: qsTr("Clear history")
                iconName: "trash"
                enabled: History.count > 0
                onClicked: clearConfirm.open()
            }
        }
    }
    Rectangle { anchors.top: top.bottom; width: parent.width; height: 1; color: PTheme.border }

    Row {
        id: tableHeader
        anchors.top: top.bottom
        anchors.topMargin: 1
        x: 20
        width: parent.width - 40
        height: 36
        Repeater {
            model: page.columns
            Item {
                required property var modelData
                width: tableHeader.width * modelData.w
                height: tableHeader.height
                Text {
                    text: modelData.title
                    x: 4
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: PTheme.fontBody
                    font.weight: Font.Medium
                    color: PTheme.textSecondary
                }
            }
        }
    }
    Rectangle { anchors.top: tableHeader.bottom; width: parent.width; height: 1; color: PTheme.border }

    ListView {
        id: list
        anchors.top: tableHeader.bottom
        anchors.topMargin: 6
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        clip: true
        model: History
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        delegate: Rectangle {
            id: row
            required property int index
            required property string name
            required property string server
            required property string proto
            required property string started
            required property string duration
            required property string outcome
            required property string outcomeText
            required property string detail
            width: list.width
            height: 48
            radius: 6
            color: index % 2 === 1 ? PTheme.rowAlt : "transparent"

            Row {
                x: 6
                width: parent.width - 12
                height: parent.height
                Column {
                    width: (list.width - 12) * page.columns[0].w
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 1
                    Text {
                        width: parent.width - 10
                        text: row.name
                        elide: Text.ElideRight
                        font.pixelSize: PTheme.fontBody + 1
                        color: PTheme.text
                    }
                    Text {
                        width: parent.width - 10
                        text: row.server
                        elide: Text.ElideRight
                        font.pixelSize: PTheme.fontSmall
                        font.family: PTheme.monoFamily
                        color: PTheme.textSecondary
                    }
                }
                Text {
                    width: (list.width - 12) * page.columns[1].w
                    text: row.started
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: PTheme.fontBody + 1
                    color: PTheme.text
                }
                Text {
                    width: (list.width - 12) * page.columns[2].w
                    text: row.duration
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: PTheme.fontBody + 1
                    color: PTheme.text
                }
                Item {
                    width: (list.width - 12) * page.columns[3].w
                    height: parent.height
                    Rectangle {
                        readonly property bool ok: row.outcome === "completed"
                        readonly property bool active: row.outcome === "active"
                        anchors.verticalCenter: parent.verticalCenter
                        width: badge.implicitWidth + 16
                        height: 22
                        radius: 5
                        color: active ? PTheme.accentSoft : (ok ? PTheme.successSoft : PTheme.warningSoft)
                        Text {
                            id: badge
                            anchors.centerIn: parent
                            text: (parent.active ? "● " : (parent.ok ? "✓ " : "⚠ ")) + row.outcomeText
                            font.pixelSize: PTheme.fontBody
                            font.weight: Font.Medium
                            color: parent.active ? PTheme.accent : (parent.ok ? PTheme.success : PTheme.warning)
                        }
                        ToolTip.visible: tipMouse.containsMouse && row.detail !== ""
                        ToolTip.text: row.detail
                        MouseArea { id: tipMouse; anchors.fill: parent; hoverEnabled: true }
                    }
                }
                Text {
                    width: (list.width - 12) * page.columns[4].w
                    text: row.proto.toUpperCase()
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: PTheme.fontBody
                    color: PTheme.textSecondary
                }
            }
        }

        Text {
            visible: list.count === 0
            anchors.centerIn: parent
            text: qsTr("No sessions yet")
            font.pixelSize: PTheme.fontLarge
            color: PTheme.textSecondary
        }
    }

    MessageDialog {
        id: clearConfirm
        text: qsTr("Clear the session history?")
        informativeText: qsTr("This removes the list of past sessions. Your saved connections stay.")
        buttons: MessageDialog.Cancel | MessageDialog.Ok
        onButtonClicked: (button) => { if (button === MessageDialog.Ok) History.clear() }
    }
}
