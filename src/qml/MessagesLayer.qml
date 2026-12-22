import QtQuick
import OpenPresenter

// Messages layer content (SPEC §4.8): rendered message slides (theme + substituted tokens), in and out with the Messages transition.
Item {
    id: root
    Repeater {
        model: Messages.list.length
        TransitionHost {
            required property int index
            anchors.fill: parent
            instantStart: true   // on air before this layer was made: a new output, or the list changed
            content: Messages.activeIndices.indexOf(index) >= 0 ? index : null
            transition: Messages.transition
            delegate: SlideView {
                property var content
                transparent: true
                live: visible   // videos inside play only while shown
                path: Messages.renderPath
                cue: content ?? -1
            }
        }
    }
}
