import QtQuick
import QtQuick.Controls.impl

// Tinted line icon from icons/<name>.svg
Item {
    id: root
    property string name
    property int size: 16
    property color color: PTheme.text
    width: size
    height: size

    IconImage {
        anchors.fill: parent
        source: root.name ? Qt.resolvedUrl("icons/" + root.name + ".svg") : ""
        sourceSize: Qt.size(root.size, root.size)
        color: root.color
    }
}
