import QtQuick
import QtQuick.Controls.Basic

// A menu item with an optional icon on the left and its keyboard shortcut
// in a dimmed column on the right, lined up the same in every font and
// language. "keys" is only shown; the shortcut itself is a Shortcut
// elsewhere. With an icon, a tick for a checked item sits on the right, so
// the icons stay in one column. A submenu gets its icon from the Menu's own
// "iconName" property, when it has one (use PMenuItem as the Menu's delegate).
MenuItem {
    id: item
    property string keys: ""
    property string iconName: ""
    readonly property string shownIcon: iconName !== "" ? iconName
                                        : (subMenu && subMenu.iconName !== undefined ? subMenu.iconName : "")
    Accessible.name: text
    Accessible.description: keys
    indicator: PIcon {
        x: item.shownIcon !== "" ? item.width - width - item.rightPadding - 4 : item.leftPadding
        y: item.topPadding + (item.availableHeight - height) / 2
        visible: item.checkable && item.checked
        name: "check"
        size: 15
        color: item.palette.windowText
    }
    contentItem: Item {
        readonly property real iconSpace: item.shownIcon !== "" ? 26 : (item.checkable ? 22 : 0)
        readonly property real rightSpace: (item.keys ? keysText.implicitWidth + 20 : 0)
                                           + (item.shownIcon !== "" && item.checkable ? 22 : 0)
                                           + (item.subMenu ? 18 : 0)
        implicitWidth: iconSpace + label.implicitWidth + rightSpace + (item.keys ? 8 : 0)
        implicitHeight: label.implicitHeight
        PIcon {
            anchors.left: parent.left
            anchors.leftMargin: 2
            anchors.verticalCenter: parent.verticalCenter
            visible: item.shownIcon !== ""
            name: item.shownIcon
            size: 16
            color: item.enabled ? item.palette.windowText : PTheme.textTertiary
            opacity: item.enabled ? 0.85 : 1
        }
        Text {
            id: label
            anchors.left: parent.left
            anchors.leftMargin: parent.iconSpace
            anchors.verticalCenter: parent.verticalCenter
            text: item.text
            font: item.font
            color: item.enabled ? item.palette.windowText : PTheme.textTertiary
            elide: Text.ElideRight
            width: Math.min(implicitWidth, parent.width - parent.iconSpace - parent.rightSpace)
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
