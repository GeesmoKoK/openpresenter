import QtQuick
import QtQuick.Controls
import OpenPresenter

// Compact text field for the Show Controls panels and their editors.
// `value` instead of `text`, for lists that also change by themselves (a message goes away, a timer ends): it does not replace
// what is being typed, unless the field shows another `owner` now.
TextField {
    id: f
    property var value
    property var owner
    property var shown
    function sync() {
        if (value === undefined || (activeFocus && owner === shown)) return
        shown = owner
        if (text !== String(value)) text = value
    }
    onValueChanged: Qt.callLater(sync)
    onOwnerChanged: Qt.callLater(sync)
    onActiveFocusChanged: Qt.callLater(sync)
    Component.onCompleted: sync()
    implicitHeight: 24
    font.pixelSize: Theme.small
    selectByMouse: true
    leftPadding: 5; rightPadding: 5; topPadding: 2; bottomPadding: 2
    verticalAlignment: Text.AlignVCenter
    color: enabled ? Theme.text : Theme.textDisabled
    background: Rectangle { radius: 3; color: Theme.control; border.color: f.activeFocus ? Theme.select : "transparent" }
}
