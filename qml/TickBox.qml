import QtQuick

// A check box drawn to match the theme, with a third "some" state for a
// group whose connections are partly ticked. Clicks are handled by the row
// it sits in, so the whole row can be clicked.
Rectangle {
    id: box
    property bool checked: false
    property bool partial: false
    width: 18; height: 18
    radius: 5
    color: checked || partial ? PTheme.accent : PTheme.surfaceRaised
    border.width: checked || partial ? 0 : 1
    border.color: PTheme.borderStrong

    // Tick
    Canvas {
        anchors.fill: parent
        visible: box.checked && !box.partial
        property color ink: PTheme.onAccent
        onInkChanged: requestPaint()
        onVisibleChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.strokeStyle = ink
            ctx.lineWidth = 2
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            ctx.beginPath()
            ctx.moveTo(width * 0.26, height * 0.52)
            ctx.lineTo(width * 0.44, height * 0.70)
            ctx.lineTo(width * 0.76, height * 0.32)
            ctx.stroke()
        }
    }
    // Dash, for "some"
    Rectangle {
        visible: box.partial
        anchors.centerIn: parent
        width: 9; height: 2; radius: 1
        color: PTheme.onAccent
    }
}
