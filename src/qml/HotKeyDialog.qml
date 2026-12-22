import QtQuick
import QtQuick.Controls
import OpenPresenter

// "Press a key" dialog for the single-key hot keys of slides and playlists (SPEC §3.1.3).
Dialog {
    id: dlg
    property string key
    property var apply
    function ask(what, current, fn) { title = qsTr("Hot Key — %1").arg(what); key = current; apply = fn; open(); field.forceActiveFocus() }
    parent: Overlay.overlay; anchors.centerIn: parent; modal: true
    standardButtons: Dialog.Ok | Dialog.Cancel
    onAccepted: apply(key)
    Column {
        spacing: 8
        Rectangle {
            id: field
            objectName: "hotKeyField"
            width: 280; height: 40; radius: 4
            color: Theme.control; border.color: activeFocus ? Theme.select : Theme.separator
            property int cursorPosition: 0      // counts as a text input, so live keys stay quiet
            Keys.onShortcutOverride: (e) => e.accepted = e.key !== Qt.Key_Escape
            Keys.onPressed: (e) => {
                e.accepted = true
                if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) dlg.accept()
                else if (e.key === Qt.Key_Backspace || e.key === Qt.Key_Delete) dlg.key = ""
                else dlg.key = KeyMap.hotKeyOf(e.key, e.modifiers) || dlg.key
            }
            Text { anchors.centerIn: parent; textFormat: Text.PlainText; text: dlg.key || qsTr("None"); color: Theme.text; font.pixelSize: 16; font.bold: true }
        }
        Label { width: 280; wrapMode: Text.Wrap; color: Theme.textDim; font.pixelSize: Theme.small; text: qsTr("Press a letter, digit or function key. Backspace removes it.") }
    }
}
