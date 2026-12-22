import QtQuick
import OpenPresenter

// Props layer content (SPEC §4.7): every prop slide, faded in/out with the Props transition.
Item {
    id: root
    Repeater {
        model: Props.allProps.length
        SlideView {
            required property int index
            anchors.fill: parent
            transparent: true
            live: visible   // videos inside play only while shown
            path: Props.renderPath
            cue: index
            opacity: Props.activeIndices.indexOf(index) >= 0 ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Props.transitionDuration * 1000 } }
        }
    }
}
