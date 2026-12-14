import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Phosphor.Core

// Plays a terminal recording (.cast) in its own window: the screen as it
// was, with play/pause, a timeline to jump through it, speed and shortened
// pauses. Text on the screen can be selected and copied.
//
// Keys: Space plays and pauses, ← and → jump 5 seconds, Home goes to the
// start, End to the end, [ and ] change the speed.
Window {
    id: win
    readonly property string path: player.path
    function load(file) {
        player.load(file)
        if (player.loaded) player.play()
    }

    width: 980
    height: 640
    minimumWidth: 520
    minimumHeight: 320
    color: PTheme.chromeSunken
    title: player.title !== "" ? player.title : qsTr("Recording")

    CastPlayer { id: player }

    readonly property var speeds: [0.5, 1, 2, 4, 8]
    function changeSpeed(by) {
        const i = speeds.indexOf(player.speed)
        player.speed = speeds[Math.max(0, Math.min(speeds.length - 1, (i < 0 ? 1 : i) + by))]
    }
    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, r = s % 60
        const two = n => (n < 10 ? "0" : "") + n
        return h > 0 ? h + ":" + two(m) + ":" + two(r) : m + ":" + two(r)
    }

    TerminalView {
        id: screen
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: bar.top }
        playback: player.terminal
        focus: true
        visible: player.loaded
        onContextMenuRequested: (x, y) => menu.popup(screen, x, y)
        Keys.onPressed: (e) => {
            switch (e.key) {
            case Qt.Key_Space: player.toggle(); break
            case Qt.Key_Left: player.step(-5); break
            case Qt.Key_Right: player.step(5); break
            case Qt.Key_Home: player.seek(0); break
            case Qt.Key_End: player.seek(player.duration); break
            case Qt.Key_BracketLeft: win.changeSpeed(-1); break
            case Qt.Key_BracketRight: win.changeSpeed(1); break
            default: return
            }
            e.accepted = true
        }
    }

    Menu {
        id: menu
        MenuItem { text: qsTr("Copy"); enabled: screen.hasSelection; onTriggered: screen.copy() }
        MenuItem { text: qsTr("Select All"); onTriggered: screen.selectAll() }
    }

    // Not a recording, or unreadable: say so.
    Column {
        visible: !player.loaded && player.error !== ""
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 420)
        spacing: 8
        Text {
            font.family: PTheme.fontFamily
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Can't play this file")
            color: PTheme.chromeText
            font.pixelSize: PTheme.fontLarge
            font.weight: Font.DemiBold
        }
        Text {
            font.family: PTheme.fontFamily
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: player.error
            color: PTheme.chromeTextSecondary
            font.pixelSize: PTheme.fontBody
        }
    }

    // Controls
    Rectangle {
        id: bar
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 48
        color: PTheme.chromeBar
        enabled: player.loaded
        Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top } height: 1; color: PTheme.chromeLine }

        Row {
            id: left
            anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
            spacing: 8
            BarButton {
                iconName: player.playing ? "media-pause" : "media-play"
                tip: player.playing ? qsTr("Pause (Space)") : qsTr("Play (Space)")
                onClicked: { player.toggle(); screen.forceActiveFocus() }
            }
            Text {
                font.family: PTheme.fontFamily
                anchors.verticalCenter: parent.verticalCenter
                text: win.clock(player.position)
                color: PTheme.chromeText
                font.pixelSize: PTheme.fontSmall + 1
                font.features: { "tnum": 1 }
                width: Math.max(implicitWidth, durationText.implicitWidth)
                horizontalAlignment: Text.AlignRight
            }
        }

        Slider {
            id: timeline
            anchors { left: left.right; right: right.left; leftMargin: 10; rightMargin: 10; verticalCenter: parent.verticalCenter }
            from: 0
            to: Math.max(player.duration, 0.001)
            focusPolicy: Qt.NoFocus
            // Follow the player, except while being dragged.
            Binding on value { value: player.position; when: !timeline.pressed }
            onMoved: player.seek(value)
            background: Rectangle {
                x: timeline.leftPadding
                y: timeline.topPadding + timeline.availableHeight / 2 - height / 2
                width: timeline.availableWidth
                height: 4
                radius: 2
                color: PTheme.chromeDivider
                Rectangle {
                    width: timeline.visualPosition * parent.width
                    height: parent.height
                    radius: 2
                    color: PTheme.glow
                }
            }
            handle: Rectangle {
                x: timeline.leftPadding + timeline.visualPosition * (timeline.availableWidth - width)
                y: timeline.topPadding + timeline.availableHeight / 2 - height / 2
                width: 14; height: 14; radius: 7
                color: timeline.pressed ? "#FFFFFF" : PTheme.chromeText
                visible: timeline.hovered || timeline.pressed
            }
        }

        Row {
            id: right
            anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
            spacing: 12
            Text {
                font.family: PTheme.fontFamily
                id: durationText
                anchors.verticalCenter: parent.verticalCenter
                text: win.clock(player.duration)
                color: PTheme.chromeTextSecondary
                font.pixelSize: PTheme.fontSmall + 1
                font.features: { "tnum": 1 }
            }
            // Speed: click for the next one.
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: speedText.implicitWidth + 16
                height: 24
                radius: 6
                color: speedMouse.containsMouse ? PTheme.chromeHover : "transparent"
                border.width: 1
                border.color: PTheme.chromeDivider
                Text {
                    font.family: PTheme.fontFamily
                    id: speedText
                    anchors.centerIn: parent
                    text: (player.speed === 0.5 ? "½" : player.speed) + "×"
                    color: PTheme.chromeText
                    font.pixelSize: PTheme.fontSmall + 1
                }
                MouseArea {
                    id: speedMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        const i = win.speeds.indexOf(player.speed)
                        player.speed = win.speeds[(i + 1) % win.speeds.length]
                    }
                }
                ToolTip.visible: speedMouse.containsMouse
                ToolTip.delay: 600
                ToolTip.text: qsTr("Speed ([ and ])")
            }
            // Long pauses shortened, on by default.
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                TickBox { anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; checked: player.shortenPauses }
                Text {
                    font.family: PTheme.fontFamily
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Skip pauses")
                    color: PTheme.chromeText
                    font.pixelSize: PTheme.fontSmall + 1
                }
                TapHandler { onTapped: player.shortenPauses = !player.shortenPauses }
                HoverHandler { id: skipHover; cursorShape: Qt.PointingHandCursor }
                ToolTip.visible: skipHover.hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Long pauses last at most a few seconds")
            }
        }
    }

    component BarButton: Rectangle {
        id: btn
        property string iconName
        property string tip
        signal clicked()
        width: 32; height: 32; radius: 8
        color: btnMouse.containsMouse ? PTheme.chromeHover : "transparent"
        PIcon { anchors.centerIn: parent; name: btn.iconName; size: 18; color: PTheme.chromeText }
        MouseArea {
            id: btnMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: btn.clicked()
        }
        ToolTip.visible: btnMouse.containsMouse
        ToolTip.delay: 600
        ToolTip.text: btn.tip
    }
}
