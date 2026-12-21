import QtQuick
import QtQuick.Effects
import QtMultimedia
import Ambon

// Audience layer stack for one screen (SPEC §4.2), bottom → top:
// Screen Color, Live Video, Media, Slide (+ presentation/slide bg colours), Announcements, Props, Messages, Mask,
// then Test Pattern / Identify. Layer visibility follows the live Look for `screenUuid`.
//
// Overlay hook for other modules: Screens.setLayerSource("liveVideo"|"announcements"|"props"|"messages", url)
// loads that QML into the matching layer of EVERY LayerStack (preview + outputs). The loaded item fills the
// layer and, if it declares them, gets `screenUuid` (string) and `preview` (bool) set.
// Items can also be parented directly via the aliases below (liveVideoLayer, announcementsLayer, ...).
Rectangle {
    id: root
    property string screenUuid: { if (Screens.revision < 0) return undefined; return Screens.firstScreen("audience") }
    property bool preview: false
    property bool keyed: false           // alpha-key outputs: transparent where nothing is drawn
    readonly property var layers: { if (Screens.revision < 0) return undefined; return Screens.liveLayers(root.screenUuid) }
    readonly property size canvasSize: { if (Screens.revision < 0) return undefined; return Screens.canvasSize(root.screenUuid) }
    readonly property alias canvas: canvas
    readonly property alias liveVideoLayer: liveVideoLayer
    readonly property alias mediaLayer: mediaLayer
    readonly property alias slideLayer: slideLayer
    readonly property alias announcementsLayer: announcementsLayer
    readonly property alias propsLayer: propsLayer
    readonly property alias messagesLayer: messagesLayer
    default property alias overlays: messagesLayer.data
    readonly property int lookMs: Math.round(Screens.liveLookDuration * 1000)
    color: keyed ? "transparent" : "black"
    clip: true

    component Layer: Item {
        property bool on: true
        anchors.fill: parent
        opacity: on ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: root.lookMs } }
    }
    component Hook: Loader {
        property string layerName
        anchors.fill: parent
        source: Screens.layerSources[layerName] || ""
        onLoaded: {
            if (item.hasOwnProperty("screenUuid")) item.screenUuid = Qt.binding(() => root.screenUuid)
            if (item.hasOwnProperty("preview")) item.preview = root.preview
        }
    }
    component LiveSlide: SlideView {
        property var content
        transparent: true
        path: content ? content.path : ""
        cue: content ? content.cue : -1
    }
    function slideTransition(c, old) { const s = c || old; return s ? Transitions.forSlide(s.path, s.cue) : Transitions.slide }

    // letterboxed canvas with the screen's aspect ratio
    Rectangle {
        id: canvas
        readonly property real k: Math.min(root.width / root.canvasSize.width, root.height / root.canvasSize.height)
        width: root.canvasSize.width * k; height: root.canvasSize.height * k
        anchors.centerIn: parent
        color: root.keyed ? "transparent" : root.layers.color
        clip: true

        Layer { id: liveVideoLayer; on: root.layers.liveVideo; Hook { layerName: "liveVideo" } }

        Layer {
            id: mediaLayer
            on: root.layers.media
            readonly property string scaling: { if (Screens.revision < 0) return undefined; return Screens.mediaScaling(App.mediaSource) }
            readonly property int fill: scaling === "fill" ? Image.PreserveAspectCrop : scaling === "stretch" ? Image.Stretch : Image.PreserveAspectFit
            TransitionHost {
                anchors.fill: parent
                content: App.mediaIsVideo ? "" : App.mediaSource
                transition: Transitions.media
                delegate: Item {
                    property var content
                    Image {   // "Scale + Blur": blurred fill behind the fitted image
                        id: backdrop
                        anchors.fill: parent
                        visible: false
                        source: mediaLayer.scaling === "blur" ? parent.content : ""
                        fillMode: Image.PreserveAspectCrop
                        sourceSize.width: 480
                        asynchronous: true
                    }
                    MultiEffect { anchors.fill: parent; source: backdrop; visible: mediaLayer.scaling === "blur"; blurEnabled: true; blur: 1; blurMax: 64 }
                    Image { anchors.fill: parent; source: parent.content || ""; fillMode: mediaLayer.fill; asynchronous: true; sourceSize.width: 1920 }
                }
            }
            VideoOutput {
                id: video
                anchors.fill: parent
                visible: App.mediaIsVideo && App.mediaSource.length > 0
                fillMode: mediaLayer.scaling === "fill" ? VideoOutput.PreserveAspectCrop : mediaLayer.scaling === "stretch" ? VideoOutput.Stretch : VideoOutput.PreserveAspectFit
                Component.onCompleted: MediaEngine.addSink(videoSink)
                Component.onDestruction: MediaEngine.removeSink(videoSink)
                NumberAnimation on opacity { id: videoIn; from: 0; to: 1; running: false; duration: Math.max(1, Transitions.media.duration * 1000) }
                Connections {
                    target: App
                    function onLayersChanged() {
                        if (App.mediaSource !== video.lastSource) {
                            video.lastSource = App.mediaSource
                            if (App.mediaIsVideo && Transitions.media.type !== "cut") videoIn.restart()
                        }
                    }
                }
                property string lastSource
            }
        }

        Layer {
            id: slideLayer
            on: root.layers.slide
            TransitionHost {
                anchors.fill: parent
                content: Screens.audienceCue >= 0 ? { path: Screens.audiencePath, cue: Screens.audienceCue } : null
                resolver: root.slideTransition
                delegate: LiveSlide {}
            }
        }

        Layer {
            id: announcementsLayer
            on: root.layers.announcements
            TransitionHost {
                anchors.fill: parent
                content: Screens.announcementCue >= 0 ? { path: Screens.announcementPath, cue: Screens.announcementCue } : null
                resolver: root.slideTransition
                delegate: LiveSlide {}
            }
            Hook { layerName: "announcements" }
        }

        Layer { id: propsLayer; on: root.layers.props; PropsLayer { anchors.fill: parent } Hook { layerName: "props" } }
        Layer { id: messagesLayer; on: root.layers.messages; MessagesLayer { anchors.fill: parent } Hook { layerName: "messages" } }

        MaskView { anchors.fill: parent; mask: root.layers.mask; visible: mask.length > 0 }

        ScreensTestPattern {
            anchors.fill: parent
            visible: Screens.testPattern.active === true && (!Screens.testPattern.screen || Screens.testPattern.screen === root.screenUuid)
            screenName: Screens.screen(root.screenUuid).name || ""
        }
    }

    // Looks ▸ Enable Identify
    Rectangle {
        visible: Screens.identify
        anchors.centerIn: parent
        width: idText.implicitWidth + 40; height: idText.implicitHeight + 20
        radius: 8; color: "#CC000000"; border.color: Theme.select; border.width: 3
        Text {
            id: idText
            anchors.centerIn: parent
            color: "white"; font.bold: true; font.pixelSize: Math.max(12, root.height * 0.07)
            horizontalAlignment: Text.AlignHCenter
            text: (Screens.screen(root.screenUuid).name || "") + "\n" + [["slide", qsTr("Slide")], ["media", qsTr("Media")], ["announcements", qsTr("Announcements")],
                    ["props", qsTr("Props")], ["messages", qsTr("Messages")], ["liveVideo", qsTr("Live Video")]]
                    .filter(l => root.layers[l[0]]).map(l => l[1]).join(" · ")
        }
    }
}
