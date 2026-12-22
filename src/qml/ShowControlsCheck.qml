import QtQuick
import QtQuick.Controls
import OpenPresenter

// Compact check box for the narrow Show Controls column.
CheckBox {
    id: c
    font.pixelSize: Theme.small
    padding: 2
    spacing: 5
    implicitHeight: 22
    indicator: Rectangle {
        x: c.leftPadding; anchors.verticalCenter: parent.verticalCenter
        width: 14; height: 14; radius: 3
        color: c.checked ? Theme.select : Theme.control
        border.color: c.activeFocus ? Theme.text : Theme.controlPressed
        Icon { anchors.centerIn: parent; visible: c.checked; name: "check"; size: 11; stroke: 3; color: "white" }
    }
    contentItem: Text { leftPadding: 14 + (c.text ? c.spacing : 0); textFormat: Text.PlainText; text: c.text; font: c.font; color: c.enabled ? Theme.text : Theme.textDisabled; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
}
