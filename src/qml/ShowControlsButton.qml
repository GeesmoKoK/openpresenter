import QtQuick
import QtQuick.Controls
import OpenPresenter

// Small icon button used inside the Show Controls panels and their editors.
AbstractButton {
    id: b
    property string iconName
    property real iconSize: 14
    property bool active: false
    property color tint: Theme.textDim
    implicitWidth: 22; implicitHeight: 22
    hoverEnabled: true
    background: Rectangle { radius: 3; color: b.down ? Theme.controlPressed : b.active ? Theme.control : b.hovered ? Theme.controlHover : "transparent" }
    contentItem: Item { Icon { anchors.centerIn: parent; name: b.iconName; size: b.iconSize; color: b.enabled ? (b.active ? Theme.text : b.tint) : Theme.textDisabled } }
    ToolTip.visible: hovered && ToolTip.text.length > 0
    ToolTip.delay: 600
}
