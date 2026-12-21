import QtQuick
import Ambon

// Messages layer content (SPEC §4.8): rendered message slides (theme + substituted tokens).
Item {
    id: root
    Timer { running: true; interval: 1500; onTriggered: console.warn('DBG msgs', Messages.list.length, JSON.stringify(Messages.activeIndices), root.width, root.height, root.visible, Messages.renderPath) }
    Repeater {
        model: Messages.list.length
        SlideView {
            required property int index
            anchors.fill: parent
            transparent: true
            path: Messages.renderPath
            cue: index
            opacity: Messages.activeIndices.indexOf(index) >= 0 ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Messages.transitionDuration * 1000 } }
        }
    }
}
