import QtQuick
import QtQuick.Controls
import OpenPresenter

// Compact text field for the Show Controls panels and their editors.
TextField {
    id: f
    implicitHeight: 24
    font.pixelSize: Theme.small
    selectByMouse: true
    leftPadding: 5; rightPadding: 5; topPadding: 2; bottomPadding: 2
    verticalAlignment: Text.AlignVCenter
    color: enabled ? Theme.text : Theme.textDisabled
    background: Rectangle { radius: 3; color: Theme.control; border.color: f.activeFocus ? Theme.select : "transparent" }
}
