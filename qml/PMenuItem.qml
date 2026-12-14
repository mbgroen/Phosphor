import QtQuick
import QtQuick.Controls.Basic

// A menu item with its keyboard shortcut in a dimmed column on the right,
// lined up the same in every font and language. "keys" is only shown; the
// shortcut itself is a Shortcut elsewhere.
MenuItem {
    id: item
    property string keys: ""
    Accessible.name: text
    Accessible.description: keys
    contentItem: Item {
        implicitWidth: label.implicitWidth + (item.keys ? keysText.implicitWidth + 28 : 0)
        implicitHeight: label.implicitHeight
        Text {
            id: label
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            text: item.text
            font: item.font
            color: item.enabled ? item.palette.windowText : PTheme.textTertiary
            elide: Text.ElideRight
            width: Math.min(implicitWidth, parent.width - (item.keys ? keysText.implicitWidth + 20 : 0))
        }
        Text {
            id: keysText
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: item.keys !== ""
            text: item.keys
            font.pixelSize: item.font.pixelSize - 1
            font.family: PTheme.fontFamily
            color: PTheme.textTertiary
        }
    }
}
