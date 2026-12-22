import QtQuick
import OpenPresenter

// Messages layer content (SPEC §4.8): rendered message slides (theme + substituted tokens).
Item {
    id: root
    Repeater {
        model: Messages.list.length
        SlideView {
            required property int index
            anchors.fill: parent
            transparent: true
            live: visible   // videos inside play only while shown
            path: Messages.renderPath
            cue: index
            opacity: Messages.activeIndices.indexOf(index) >= 0 ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Messages.transitionDuration * 1000 } }
        }
    }
}
