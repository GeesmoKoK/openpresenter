import QtQuick
import QtQuick.Controls as C
import OpenPresenter

// Flat text field; shadows QtQuick.Controls' TextField in every file that imports OpenPresenter last.
C.TextField {
    id: f
    implicitHeight: 26
    leftPadding: 7; rightPadding: 7; topPadding: 2; bottomPadding: 2
    verticalAlignment: Text.AlignVCenter
    color: enabled ? Theme.text : Theme.textDisabled
    selectionColor: Theme.select; selectedTextColor: Theme.selectInk
    background: Rectangle { implicitWidth: 120; color: Theme.field; border.color: f.activeFocus ? Theme.select : "transparent" }
}
