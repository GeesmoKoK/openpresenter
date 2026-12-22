import QtQuick
import OpenPresenter

// Props layer content (SPEC §4.7): every prop slide, in and out with the Props transition.
Item {
    id: root
    Repeater {
        model: Props.allProps.length
        TransitionHost {
            required property int index
            anchors.fill: parent
            instantStart: true   // on air before this layer was made: a new output, or the list changed
            content: Props.activeIndices.indexOf(index) >= 0 ? index : null
            transition: Props.transition
            delegate: SlideView {
                property var content
                transparent: true
                live: visible   // videos inside play only while shown
                path: Props.renderPath
                cue: content ?? -1
            }
        }
    }
}
