import QtQuick

// Makes a tile of Show Controls draggable onto slides, by its MouseArea, which keeps its clicks.
// `action` is a complete action: {type, target, targetName…}.
Item {
    id: root
    required property MouseArea area
    property var action
    readonly property string payload: action ? JSON.stringify(action) : ""
    readonly property bool dragging: area.drag.active && (area.pressedButtons & Qt.LeftButton) !== 0 && payload !== ""
    Component.onCompleted: { area.drag.target = ghost; area.preventStealing = true }   // else the list flicks when the mouse goes up or down first
    Drag.dragType: Drag.Automatic
    Drag.active: dragging
    Drag.supportedActions: Qt.CopyAction
    Drag.mimeData: ({ "application/x-openpresenter-target": payload })
    Item { id: ghost }
}
