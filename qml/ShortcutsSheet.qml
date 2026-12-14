import QtQuick
import QtQuick.Controls.Basic

// Every keyboard shortcut in one place, the same on every platform (only
// ⌘ on a Mac becomes Ctrl elsewhere). Opened from the command bar or with
// ⌘/ (Ctrl+Shift+/).
Popup {
    id: sheet
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    focus: true
    width: Math.min(520, parent ? parent.width - 60 : 520)
    height: Math.min(content.implicitHeight + 48, parent ? parent.height - 60 : 600)
    padding: 24
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, PTheme.dark ? 0.5 : 0.3) }
    background: Rectangle { radius: PTheme.radiusLarge; color: PTheme.surfaceRaised; border.color: PTheme.border }

    readonly property var groups: [
        { title: qsTr("Connections"), rows: [
            [qsTr("New connection"), PTheme.keys("⌘N", "Ctrl+N")],
            [qsTr("Find, or type an address to connect"), PTheme.keys("⌘K or ⌘F", "Ctrl+K or Ctrl+F")],
            [qsTr("Move between connections"), qsTr("Arrow keys")],
            [qsTr("Connect to the selected one"), qsTr("Return")],
            [qsTr("Star or unstar it"), qsTr("Space")],
            [qsTr("Its menu (edit, move, delete)"), PTheme.keys("⌘⌫ or Menu key", "Shift+F10 or Menu key")],
            [qsTr("Fold a sidebar section up or open it"), qsTr("Return or Space, ← →")],
            [qsTr("Session log"), PTheme.keys("⇧⌘H", "Ctrl+Shift+H")],
            [qsTr("Settings"), PTheme.keys("⌘,", "Ctrl+,")],
            [qsTr("Keyboard shortcuts"), PTheme.keys("⌘/", "Ctrl+Shift+/")] ] },
        { title: qsTr("Remote screens (VNC, RDP, SPICE)"), rows: [
            [qsTr("Zoom in / out"), PTheme.keys("⌥⌘+ / ⌥⌘−", "Ctrl+Alt++ / Ctrl+Alt+−")],
            [qsTr("Switch between Fit and zoomed in"), PTheme.keys("⌥⌘0", "Ctrl+Alt+0")],
            [qsTr("Move around while zoomed in"), PTheme.keys("⌥⌘ + arrow keys", "Ctrl+Alt + arrow keys")] ] },
        { title: qsTr("Terminals (SSH, serial)"), rows: [
            [qsTr("Larger / smaller text"), PTheme.keys("⌘+ / ⌘−", "Ctrl+Shift++ / Ctrl+Shift+−")] ] },
        { title: qsTr("Recordings"), rows: [
            [qsTr("Play / pause"), qsTr("Space")],
            [qsTr("Back / forward 5 seconds"), qsTr("← / →")],
            [qsTr("Slower / faster"), "[ / ]"] ] }
    ]

    contentItem: Flickable {
        contentHeight: content.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: content
            width: parent.width
            spacing: 14
            Text {
                font.family: PTheme.fontFamily
                text: qsTr("Keyboard Shortcuts")
                font.pixelSize: PTheme.fontTitle
                font.weight: Font.Bold
                color: PTheme.text
            }
            Repeater {
                model: sheet.groups
                Column {
                    required property var modelData
                    width: content.width
                    spacing: 6
                    Text {
                        font.family: PTheme.fontFamily
                        text: modelData.title
                        font.pixelSize: PTheme.fontBody
                        font.weight: Font.DemiBold
                        color: PTheme.textSecondary
                    }
                    Repeater {
                        model: modelData.rows
                        Item {
                            required property var modelData
                            width: content.width
                            height: 24
                            Text {
                                font.family: PTheme.fontFamily
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - keyText.width - 16
                                elide: Text.ElideRight
                                text: modelData[0]
                                font.pixelSize: PTheme.fontBody
                                color: PTheme.text
                            }
                            Rectangle {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                width: keyText.implicitWidth + 12
                                height: 22
                                radius: 5
                                color: PTheme.surface
                                border.color: PTheme.border
                                Text {
                                    font.family: PTheme.fontFamily
                                    id: keyText
                                    anchors.centerIn: parent
                                    text: modelData[1]
                                    font.pixelSize: PTheme.fontSmall + 1
                                    color: PTheme.textSecondary
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
