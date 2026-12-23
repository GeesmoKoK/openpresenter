import QtQuick

// Lets a slide of the slide view be dragged with the mouse; a finger on it scrolls the slides. The drag itself belongs to `carrier`:
// a drop makes the slides anew, and Qt must not lose the item of a drag that is still ending.
DragHandler {
    id: root
    property string payload
    required property Item carrier
    readonly property bool dragging: active
    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    grabPermissions: PointerHandler.CanTakeOverFromAnything
    onActiveChanged: if (active) carrier.carry(payload)
}
