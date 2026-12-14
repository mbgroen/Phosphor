import QtQuick
import QtQuick.Controls.Basic

// A question or message drawn by Phosphor, so it looks the same on macOS,
// Windows and Linux (the native message boxes don't). Use "destructive" for
// something that can't be undone: the confirm button turns red and Return
// picks Cancel unless you Tab to it.
Popup {
    id: dlg
    property string text
    property string informativeText
    property string confirmText: qsTr("OK")
    property string cancelText: qsTr("Cancel")
    property bool showCancel: true
    property bool destructive: false
    signal accepted()
    signal rejected()

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    focus: true
    width: Math.min(420, parent ? parent.width - 60 : 420)
    padding: 22
    closePolicy: Popup.CloseOnEscape
    onClosed: if (!done) rejected()
    onOpened: { done = false; (destructive && showCancel ? cancelButton : okButton).forceActiveFocus(Qt.TabFocusReason) }
    property bool done: false
    function accept() { done = true; close(); accepted() }
    function reject() { done = true; close(); rejected() }

    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, PTheme.dark ? 0.5 : 0.3) }
    background: Rectangle {
        radius: PTheme.radiusLarge
        color: PTheme.surfaceRaised
        border.color: PTheme.border
    }

    contentItem: Column {
        spacing: 10
        Keys.onReturnPressed: (dlg.destructive && cancelButton.activeFocus) ? dlg.reject() : dlg.accept()
        Keys.onEnterPressed: (dlg.destructive && cancelButton.activeFocus) ? dlg.reject() : dlg.accept()
        Text {
            font.family: PTheme.fontFamily
            width: parent.width
            text: dlg.text
            wrapMode: Text.WordWrap
            font.pixelSize: PTheme.fontLarge
            font.weight: Font.DemiBold
            color: PTheme.text
        }
        Text {
            font.family: PTheme.fontFamily
            width: parent.width
            visible: dlg.informativeText !== ""
            text: dlg.informativeText
            wrapMode: Text.WordWrap
            font.pixelSize: PTheme.fontBody
            color: PTheme.textSecondary
        }
        Item { width: 1; height: 6 }
        Row {
            anchors.right: parent.right
            spacing: 8
            PButton {
                id: cancelButton
                visible: dlg.showCancel
                text: dlg.cancelText
                onClicked: dlg.reject()
            }
            PButton {
                id: okButton
                kind: dlg.destructive ? "danger" : "primary"
                text: dlg.confirmText
                onClicked: dlg.accept()
            }
        }
    }
}
