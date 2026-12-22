import QtQuick
import QtMultimedia
import OpenPresenter

// Picture of one video input. Showing it does not start the camera: only LiveVideo.show() / preview() do.
VideoOutput {
    id: out
    property string uuid
    fillMode: VideoOutput.PreserveAspectFit
    onUuidChanged: LiveVideo.attach(videoSink, uuid)
    Component.onCompleted: LiveVideo.attach(videoSink, uuid)
    Component.onDestruction: LiveVideo.attach(videoSink, "")
}
