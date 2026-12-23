import QtQuick

// Makes a slide of the slide view draggable to another place, with the mouse only: a finger on it scrolls the slides.
Item {
    id: root
    property string payload
    readonly property bool dragging: mouse.active
    Drag.dragType: Drag.Automatic
    Drag.active: dragging
    Drag.supportedActions: Qt.CopyAction
    Drag.mimeData: ({ "application/x-openpresenter-slides": payload })
    DragHandler {
        id: mouse
        parent: root.parent
        target: null
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        grabPermissions: PointerHandler.CanTakeOverFromAnything
    }
}
