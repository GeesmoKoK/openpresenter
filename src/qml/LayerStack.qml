import QtQuick
import OpenPresenter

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
    property bool ignoreColors: Prefs.value("screens/ignoreBackgroundColors", false)
    Connections { target: Prefs; function onChanged() { root.ignoreColors = Prefs.value("screens/ignoreBackgroundColors", false) } }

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
        property var media: MediaEngine.current   // what is under it
        transparent: true
        live: true
        showBackground: !root.ignoreColors && !media.foreground   // foreground media covers the background colours (SPEC §4.2)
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

        Layer { id: liveVideoLayer; on: root.layers.liveVideo; LiveVideoLayer { anchors.fill: parent } Hook { layerName: "liveVideo" } }

        Layer {
            id: mediaLayer
            on: root.layers.media
            TransitionHost {
                anchors.fill: parent
                content: MediaEngine.current.id ? MediaEngine.current : null
                identity: (c) => c ? c.id : 0        // an edit in the inspector is not a new cue
                resolver: (c) => MediaEngine.transitionFor(c || ({}))
                delegate: MediaView {}
            }
        }

        Layer {
            id: slideLayer
            on: root.layers.slide
            TransitionHost {
                anchors.fill: parent
                identity: (c) => c ? c.cue : 0       // a new file name is not a new slide
                content: Screens.audienceSlide >= 0 ? { path: Screens.audiencePath, cue: Screens.audienceSlide } : null
                resolver: root.slideTransition
                delegate: LiveSlide { theme: root.layers.theme }
            }
            Text {   // Settings > General > Copyright Display
                objectName: "copyright"
                visible: Screens.audienceSlide >= 0 && text.length > 0
                textFormat: Text.PlainText; text: App.copyrightText
                width: parent.width * 0.9
                anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: parent.height * 0.02 }
                color: "white"; style: Text.Outline; styleColor: "black"
                font.pixelSize: Math.max(1, parent.height * 0.022); wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
            }
        }

        Layer {
            id: announcementsLayer
            on: root.layers.announcements
            TransitionHost {   // media of the announcement slides, apart from the Media layer
                anchors.fill: parent
                content: MediaEngine.announcement.id ? MediaEngine.announcement : null
                identity: (c) => c ? c.id : 0
                resolver: (c) => MediaEngine.transitionFor(c || ({}), true)
                delegate: MediaView {}
            }
            TransitionHost {
                anchors.fill: parent
                identity: (c) => c ? c.cue : 0
                content: Screens.announcementSlide >= 0 ? { path: Screens.announcementPath, cue: Screens.announcementSlide } : null
                resolver: root.slideTransition
                delegate: LiveSlide { media: MediaEngine.announcement }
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
            textFormat: Text.PlainText; text: (Screens.screen(root.screenUuid).name || "") + "\n" + [["slide", qsTr("Slide")], ["media", qsTr("Media")], ["announcements", qsTr("Announcements")],
                    ["props", qsTr("Props")], ["messages", qsTr("Messages")], ["liveVideo", qsTr("Live Video")]]
                    .filter(l => root.layers[l[0]]).map(l => l[1]).join(" · ")
        }
    }
}
