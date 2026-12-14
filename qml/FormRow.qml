import QtQuick

// Label on the left, control(s) on the right.
Item {
    id: row
    property string label
    property string hint
    property color hintColor: PTheme.textTertiary
    default property alias content: holder.data
    width: parent ? parent.width : 400
    height: Math.max(30, holder.childrenRect.height) + (hint ? hintText.implicitHeight + 3 : 0)

    Text {
        font.family: PTheme.fontFamily
        text: row.label
        width: 150
        horizontalAlignment: Text.AlignRight
        font.pixelSize: PTheme.fontBody
        color: PTheme.textSecondary
        y: 7
    }
    Item {
        id: holder
        x: 166
        width: row.width - 166
        height: childrenRect.height
    }
    Text {
        font.family: PTheme.fontFamily
        id: hintText
        visible: row.hint !== ""
        x: 166
        width: row.width - 166
        y: holder.height + 3
        text: row.hint
        wrapMode: Text.WordWrap
        font.pixelSize: PTheme.fontSmall
        color: row.hintColor
    }
}
