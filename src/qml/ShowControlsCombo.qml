import QtQuick
import QtQuick.Controls
import OpenPresenter

// Compact drop-down for the narrow Show Controls column.
ComboBox {
    id: c
    implicitHeight: 22
    font.pixelSize: Theme.small
    leftPadding: 6; rightPadding: 18; topPadding: 0; bottomPadding: 0
    background: Rectangle { radius: 3; color: c.hovered ? Theme.controlHover : Theme.control }
    indicator: Icon { anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter; name: "chevron"; size: 11; color: Theme.textDim }
}
