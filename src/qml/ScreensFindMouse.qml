import QtQuick
import OpenPresenter

// Find My Mouse (Window ▸ Find My Mouse, Alt+M): a shrinking ring around the pointer of this window.
Item {
    id: root
    z: 10000
    HoverHandler { id: hover }
    Rectangle {
        id: ring
        property real r: 0
        visible: anim.running
        x: hover.point.position.x - r; y: hover.point.position.y - r
        width: r * 2; height: r * 2; radius: r
        color: "transparent"; border.color: Theme.live; border.width: 6
    }
    NumberAnimation { id: anim; target: ring; property: "r"; from: 260; to: 12; duration: 900; easing.type: Easing.OutCubic }
    Connections {
        target: Screens
        function onWindowRequested(name) { if (name === "findMouse" && (hover.hovered || root.Window.active)) anim.restart() }
    }
}
