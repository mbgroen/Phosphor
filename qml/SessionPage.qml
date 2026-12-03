import QtQuick
import QtQuick.Controls.Basic
import Phosphor.Core

// A live remote session: toolbar on top, remote screen below, and overlays
// for connecting, signing in and errors.
Rectangle {
    id: page
    property Session session
    signal closed()
    signal toggleFullScreen()
    signal toggleSidebar()
    property bool sidebarShown: true
    color: "#08090A"

    readonly property string status: session ? session.status : ""

    // Session bar: always dark, so it reads as part of the remote screen
    Rectangle {
        id: header
        width: parent.width
        height: 46
        color: "#0B0E0F"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#1F2729" }

        ToolIcon {
            id: sidebarToggle
            x: 8
            anchors.verticalCenter: parent.verticalCenter
            iconName: "sidebar"
            tip: page.sidebarShown ? qsTr("Hide sidebar") : qsTr("Show sidebar")
            onClicked: page.toggleSidebar()
        }
        Rectangle {
            id: stateDot
            anchors.left: sidebarToggle.right
            anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            width: 8; height: 8; radius: 4
            color: page.status === "connected" ? PTheme.success
                 : (page.status === "failed" || page.status === "unsupported" || page.status === "closed") ? PTheme.danger
                 : PTheme.warning
        }
        Text {
            id: titleText
            anchors.left: stateDot.right
            anchors.leftMargin: 9
            anchors.verticalCenter: parent.verticalCenter
            text: page.session ? page.session.name : ""
            font.pixelSize: PTheme.fontBody + 1
            font.weight: Font.DemiBold
            color: "#E6ECEA"
        }
        Text {
            anchors.left: titleText.right
            anchors.leftMargin: 10
            anchors.right: tools.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
            text: {
                if (!page.session) return ""
                let s = page.session.host
                if (page.session.frameWidth > 0) s += "  ·  " + page.session.frameWidth + "×" + page.session.frameHeight
                if (page.session.serverName) s += "  ·  " + page.session.serverName
                return s
            }
            font.pixelSize: PTheme.fontSmall + 1
            font.family: PTheme.monoFamily
            color: "#7F8D89"
        }

        Row {
            id: tools
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            ToolIcon {
                iconName: "fit"
                tip: page.session && page.session.scaleToFit ? qsTr("Show at actual size") : qsTr("Scale to fit window")
                checked: page.session && page.session.scaleToFit
                enabled: page.status === "connected"
                onClicked: page.session.scaleToFit = !page.session.scaleToFit
            }
            ToolIcon {
                iconName: "eye"
                tip: page.session && page.session.viewOnly ? qsTr("View only: on (click to control)") : qsTr("View only: off")
                checked: page.session && page.session.viewOnly
                enabled: page.status === "connected"
                onClicked: page.session.viewOnly = !page.session.viewOnly
            }
            ToolIcon {
                iconName: "keyboard"
                tip: qsTr("Send Ctrl+Alt+Del")
                enabled: page.status === "connected"
                onClicked: page.session.sendCtrlAltDel()
            }
            ToolIcon {
                iconName: "expand"
                tip: qsTr("Full screen")
                onClicked: page.toggleFullScreen()
            }
            Rectangle { width: 1; height: 20; color: "#26302F"; anchors.verticalCenter: parent.verticalCenter }
            Rectangle {
                width: discRow.implicitWidth + 20; height: 28
                radius: 14
                anchors.verticalCenter: parent.verticalCenter
                color: discMouse.containsMouse ? Qt.alpha(PTheme.danger, 0.22) : "transparent"
                border.color: Qt.alpha(PTheme.danger, 0.5)
                Row {
                    id: discRow
                    anchors.centerIn: parent
                    spacing: 5
                    PIcon { name: "close"; size: 13; color: "#FF8A80"; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Disconnect"); font.pixelSize: PTheme.fontBody; color: "#FF8A80"; anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea { id: discMouse; anchors.fill: parent; hoverEnabled: true; onClicked: page.closed() }
            }
        }
    }

    // Remote screen
    Flickable {
        id: flick
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        interactive: false // the remote screen gets the mouse; use scrollbars or the wheel outside
        visible: page.status === "connected"
        readonly property bool fit: page.session ? page.session.scaleToFit : true
        contentWidth: fit ? width : Math.max(width, view.width)
        contentHeight: fit ? height : Math.max(height, view.height)
        ScrollBar.vertical: ScrollBar { policy: flick.fit ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded }
        ScrollBar.horizontal: ScrollBar { policy: flick.fit ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded }

        RemoteView {
            id: view
            session: page.session
            focus: true
            width: flick.fit ? flick.width : contentWidth / Screen.devicePixelRatio
            height: flick.fit ? flick.height : contentHeight / Screen.devicePixelRatio
        }
    }

    onStatusChanged: if (status === "connected") view.forceActiveFocus()

    // Connecting / failed / unsupported overlay
    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: header.height / 2
        spacing: 14
        width: Math.min(460, parent.width - 40)
        visible: page.status !== "connected" && page.status !== "authenticating"

        BusyIndicator {
            anchors.horizontalCenter: parent.horizontalCenter
            running: page.status === "connecting"
            visible: running
        }
        PIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: page.status === "failed" || page.status === "unsupported" || page.status === "closed"
            name: page.status === "unsupported" ? "monitor" : "vnc"
            size: 42
            color: "#8A8B91"
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: page.status === "connecting" ? (page.session ? page.session.message : "")
                 : page.status === "unsupported" ? qsTr("Coming soon")
                 : page.status === "closed" ? qsTr("Disconnected")
                 : qsTr("Couldn't connect")
            font.pixelSize: PTheme.fontLarge + 1
            font.weight: Font.DemiBold
            color: "#ECECEE"
        }
        Text {
            width: parent.width
            visible: page.status !== "connecting"
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: page.session ? page.session.message : ""
            font.pixelSize: PTheme.fontBody
            color: "#A0A1A7"
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            PButton {
                visible: page.status === "failed" || page.status === "closed"
                kind: "primary"
                text: qsTr("Try again")
                onClicked: page.session.reconnect()
            }
            PButton {
                text: page.status === "connecting" ? qsTr("Cancel") : qsTr("Close")
                onClicked: page.closed()
            }
        }
    }

    // Sign-in card
    Rectangle {
        id: auth
        visible: page.status === "authenticating"
        anchors.centerIn: parent
        width: 360
        height: authColumn.implicitHeight + 40
        radius: 12
        color: PTheme.surfaceRaised
        border.color: PTheme.border
        onVisibleChanged: if (visible) { pw.text = ""; (userField.visible ? userField : pw).forceActiveFocus() }

        Column {
            id: authColumn
            anchors.fill: parent
            anchors.margins: 20
            spacing: 10
            Text {
                text: page.session ? qsTr("Sign in to %1").arg(page.session.name) : ""
                font.pixelSize: PTheme.fontLarge
                font.weight: Font.Bold
                color: PTheme.text
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: page.session && page.session.needsUsername
                      ? qsTr("The server asks for a user name and password.")
                      : qsTr("The server asks for its VNC password.")
                font.pixelSize: PTheme.fontBody
                color: PTheme.textSecondary
            }
            PTextField {
                id: userField
                width: parent.width
                visible: page.session && page.session.needsUsername
                placeholderText: qsTr("User name")
                onAccepted: pw.forceActiveFocus()
            }
            PTextField {
                id: pw
                width: parent.width
                echoMode: TextInput.Password
                placeholderText: qsTr("Password")
                onAccepted: page.submitCredentials()
            }
            CheckBox {
                id: remember
                checked: true
                text: qsTr("Remember in the system keychain")
                font.pixelSize: PTheme.fontBody
                contentItem: Text {
                    text: remember.text
                    font: remember.font
                    color: PTheme.text
                    leftPadding: remember.indicator.width + 6
                    verticalAlignment: Text.AlignVCenter
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                PButton { text: qsTr("Cancel"); onClicked: page.session.cancelCredentials() }
                PButton { kind: "primary"; text: qsTr("Sign in"); onClicked: page.submitCredentials() }
            }
        }
    }

    function submitCredentials() {
        session.provideCredentials(userField.text, pw.text, remember.checked)
    }

    component ToolIcon: Rectangle {
        id: tool
        property string iconName
        property string tip
        property bool checked: false
        signal clicked()
        width: 32; height: 30
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        radius: 6
        opacity: enabled ? 1 : 0.4
        color: checked ? Qt.alpha(PTheme.accent, 0.16) : (toolMouse.containsMouse ? "#1C2427" : "transparent")
        PIcon {
            anchors.centerIn: parent
            name: tool.iconName
            size: 19
            color: tool.checked ? "#2BD3A2" : "#A7B4B0"
        }
        MouseArea {
            id: toolMouse
            anchors.fill: parent
            hoverEnabled: true
            onClicked: tool.clicked()
        }
        ToolTip.visible: toolMouse.containsMouse
        ToolTip.delay: 500
        ToolTip.text: tip
    }
}
