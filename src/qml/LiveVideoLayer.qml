import QtQuick
import QtMultimedia
import OpenPresenter

// Video Input layer: the input on air (LiveVideo.live), changed with the global media transition.
TransitionHost {
    content: LiveVideo.live.length ? { uuid: LiveVideo.live } : null
    transition: Transitions.media
    delegate: LiveVideoPicture { property var content; uuid: content ? content.uuid : "" }
}
