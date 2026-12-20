import QtQuick
import QtMultimedia
import Ambon

// The audience layer stack, bottom → top: Live Video, Media, Slide, Announcements, Props, Messages (SPEC §4).
Rectangle {
    id: root
    color: "black"
    clip: true
    default property alias overlays: overlayLayer.data

    // Media layer
    Image {
        anchors.fill: parent
        visible: !App.mediaIsVideo && App.mediaSource.length > 0
        source: App.mediaIsVideo ? "" : App.mediaSource
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        sourceSize.width: 1920
    }
    VideoOutput {
        id: video
        anchors.fill: parent
        visible: App.mediaIsVideo && App.mediaSource.length > 0
        fillMode: VideoOutput.PreserveAspectFit
        Component.onCompleted: MediaEngine.addSink(videoSink)
        Component.onDestruction: MediaEngine.removeSink(videoSink)
    }
    // Slide layer
    SlideView {
        id: slide
        anchors.fill: parent
        transparent: true
        path: App.livePath
        cue: App.liveCue
        visible: App.slideLayer
        opacity: visible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 300 } }
    }
    Item { id: overlayLayer; anchors.fill: parent }
}
