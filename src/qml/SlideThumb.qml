import QtQuick
import OpenPresenter

// A slide with its picture or video: a Background under everything, a Foreground over the slide's background, both under the text.
Item {
    id: root
    property string path
    property int cue: -1
    property var media: ({})      // SlidesModel role: {file, foreground, scaling}
    readonly property bool hasMedia: !!media.file
    Rectangle { anchors.fill: parent; visible: root.hasMedia; color: "black" }
    Image {
        anchors.fill: parent
        visible: root.hasMedia
        source: { if (MediaThumbs.revision < 0 || !root.hasMedia) return ""; return MediaThumbs.thumb(root.media.file) }
        sourceSize.width: 480
        asynchronous: true
        clip: true
        fillMode: root.media.scaling === "fill" ? Image.PreserveAspectCrop : root.media.scaling === "stretch" ? Image.Stretch : Image.PreserveAspectFit
    }
    SlideView { anchors.fill: parent; path: root.path; cue: root.cue; transparent: root.hasMedia; showBackground: !root.media.foreground }
}
