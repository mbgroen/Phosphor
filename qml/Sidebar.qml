import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: sidebar
    // "all" | "favorites" | "history" | "group:<name>" | "session:<id>"
    property string selection: "all"
    signal selected(string key)
    signal settingsRequested()

    color: PTheme.sidebar

    Rectangle { // divider
        anchors.right: parent.right
        width: 1; height: parent.height
        color: PTheme.border
    }

    Flickable {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: privacy.top
        anchors.margins: 12
        anchors.topMargin: 14
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            width: parent.width
            spacing: 2

            // App header
            Item {
                width: parent.width
                height: 40
                Image {
                    id: logo
                    source: Qt.resolvedUrl("icons/app.svg")
                    sourceSize: Qt.size(30, 30)
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    id: appName
                    text: "Phosphor"
                    font.pixelSize: PTheme.fontTitle + 1
                    font.weight: Font.Bold
                    color: PTheme.text
                    anchors.left: logo.right
                    anchors.leftMargin: 9
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: "v" + AppVersion
                    font.pixelSize: PTheme.fontSmall + 1
                    color: PTheme.textTertiary
                    anchors.left: appName.right
                    anchors.leftMargin: 7
                    anchors.baseline: appName.baseline
                }
                PIcon {
                    name: "gear"
                    size: 17
                    color: gearMouse.containsMouse ? PTheme.accent : PTheme.textTertiary
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    MouseArea {
                        id: gearMouse
                        anchors.fill: parent
                        anchors.margins: -6
                        hoverEnabled: true
                        onClicked: sidebar.settingsRequested()
                    }
                }
            }

            SectionTitle { text: qsTr("Connections") }
            SidebarItem {
                iconName: "grid"; label: qsTr("All"); count: Store.count
                selected: sidebar.selection === "all"
                onClicked: sidebar.selected("all")
            }
            SidebarItem {
                iconName: "star"; label: qsTr("Favorites"); count: Store.favoriteCount
                selected: sidebar.selection === "favorites"
                onClicked: sidebar.selected("favorites")
            }
            SidebarItem {
                iconName: "clock"; label: qsTr("History")
                selected: sidebar.selection === "history"
                onClicked: sidebar.selected("history")
            }

            SectionTitle { text: qsTr("Groups"); visible: Store.groups.length > 0 }
            Repeater {
                model: Store.groups
                SidebarItem {
                    required property var modelData
                    iconName: "folder"; label: modelData.name; count: modelData.count
                    selected: sidebar.selection === "group:" + modelData.name
                    onClicked: sidebar.selected("group:" + modelData.name)
                }
            }

            SectionTitle { text: qsTr("Open sessions"); visible: Sessions.count > 0 }
            Repeater {
                model: Sessions
                SidebarItem {
                    required property string sessionId
                    required property string name
                    required property string status
                    iconName: ""
                    label: name
                    dotColor: status === "connected" ? PTheme.success
                            : (status === "failed" || status === "unsupported") ? PTheme.danger : PTheme.warning
                    selected: sidebar.selection === "session:" + sessionId
                    onClicked: sidebar.selected("session:" + sessionId)
                }
            }
        }
    }

    // Privacy note, like a promise on the bottom of the sidebar
    Rectangle {
        id: privacy
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12
        height: privacyText.implicitHeight + 20
        radius: 8
        color: PTheme.successSoft
        border.color: Qt.alpha(PTheme.success, 0.35)
        PIcon {
            id: shieldIcon
            name: "shield"
            size: 16
            color: PTheme.success
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: 10
        }
        Column {
            id: privacyText
            anchors.left: shieldIcon.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 8
            anchors.rightMargin: 10
            anchors.topMargin: 10
            spacing: 2
            Text {
                width: parent.width
                text: qsTr("Your data stays on this computer")
                font.pixelSize: PTheme.fontSmall + 1
                font.weight: Font.DemiBold
                color: PTheme.text
                wrapMode: Text.WordWrap
            }
            Text {
                width: parent.width
                text: qsTr("Open source · no account · no tracking · direct connections")
                font.pixelSize: PTheme.fontSmall
                color: PTheme.textSecondary
                wrapMode: Text.WordWrap
            }
        }
    }

    component SectionTitle: Text {
        topPadding: 14
        bottomPadding: 4
        leftPadding: 6
        font.pixelSize: PTheme.fontSmall + 1
        font.weight: Font.Medium
        color: PTheme.textTertiary
    }
}
