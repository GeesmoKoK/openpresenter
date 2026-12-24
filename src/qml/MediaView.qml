import QtQuick
import QtQuick.Effects
import QtMultimedia
import OpenPresenter

// Draws one media cue (MediaEngine.current map, see mediacue.h) with its inspector settings: crop, native rotation, flip,
// scaling + alignment or custom bounds, blurred backdrop, effects and the fade level of its video channel.
// Delegate of the Media layer's TransitionHost; also used by the inspector's preview (`sink` false: poster image only).
Item {
    id: view
    property var content
    property bool sink: true
    property url poster              // shown instead of the live video when sink is false
    readonly property var c: content || ({})
    readonly property bool video: sink && c.video === true
    readonly property var generated: { if (Backgrounds.revision < 0 || video || !c.source || c.video) return ({}); return Backgrounds.read(String(c.source)) }   // drawn, not played
    readonly property int channel: video && c.channel !== undefined ? c.channel : -1
    readonly property real level: channel >= 0 ? MediaEngine.levels[channel] : 1
    readonly property bool toBlack: channel >= 0 && MediaEngine.blacks[channel] === true
    readonly property var fx: (c.effects || []).filter(e => e.enabled && e.mode > 0).slice(0, 8)

    onChannelChanged: MediaEngine.attach(out.videoSink, channel)
    Component.onCompleted: if (channel >= 0) MediaEngine.attach(out.videoSink, channel)
    Component.onDestruction: MediaEngine.detach(out.videoSink)

    // geometry, in canvas pixels
    readonly property size pixels: generated.type ? Qt.size(width, height) : video ? (out.sourceRect.width > 0 ? Qt.size(out.sourceRect.width, out.sourceRect.height) : Qt.size(c.naturalW || width, c.naturalH || height))
                                         : (img.implicitWidth > 0 ? Qt.size(img.implicitWidth, img.implicitHeight) : Qt.size(width, height))
    readonly property var crop: {
        if (!c.crop) return { l: 0, t: 0, r: 0, b: 0 }
        const w = c.naturalW || pixels.width, h = c.naturalH || pixels.height, f = (v, d) => Math.max(0, Math.min(0.95, (v || 0) / d))
        const l = f(c.cropL, w), t = f(c.cropT, h)
        return { l: l, t: t, r: Math.min(f(c.cropR, w), 0.95 - l), b: Math.min(f(c.cropB, h), 0.95 - t) }
    }
    readonly property bool sideways: (c.rotation || 0) % 180 !== 0
    readonly property rect frame: {
        if (c.scaling === "custom") return Qt.rect(c.boundsX / 1920 * width, c.boundsY / 1080 * height, c.boundsW / 1920 * width, c.boundsH / 1080 * height)
        if (c.scaling === "stretch") return Qt.rect(0, 0, width, height)
        let w = pixels.width * (1 - crop.l - crop.r), h = pixels.height * (1 - crop.t - crop.b)
        if (sideways) [w, h] = [h, w]
        const k = c.scaling === "fill" ? Math.max(width / w, height / h) : Math.min(width / w, height / h)
        const a = c.align || 0   // 0 centre, then clockwise from top left
        const ax = [0.5, 0, 0.5, 1, 1, 1, 0.5, 0, 0][a], ay = [0.5, 0, 0, 0, 0.5, 1, 1, 1, 0.5][a]
        return Qt.rect((width - w * k) * ax, (height - h * k) * ay, w * k, h * k)
    }

    Item {
        id: stage
        anchors.fill: parent
        opacity: view.toBlack ? 1 : view.level
        clip: true
        layer.enabled: view.fx.length > 0
        layer.effect: ShaderEffect {
            readonly property vector2d texel: Qt.vector2d(1 / Math.max(1, stage.width), 1 / Math.max(1, stage.height))
            function pick(i, k) { const e = view.fx[i]; return e ? e[k] : 0 }
            function tint(i) { const e = view.fx[i]; return e && e.color !== undefined ? e.color : "white" }
            readonly property vector4d modesA: Qt.vector4d(pick(0, "mode"), pick(1, "mode"), pick(2, "mode"), pick(3, "mode"))
            readonly property vector4d modesB: Qt.vector4d(pick(4, "mode"), pick(5, "mode"), pick(6, "mode"), pick(7, "mode"))
            readonly property vector4d amountsA: Qt.vector4d(pick(0, "amount"), pick(1, "amount"), pick(2, "amount"), pick(3, "amount"))
            readonly property vector4d amountsB: Qt.vector4d(pick(4, "amount"), pick(5, "amount"), pick(6, "amount"), pick(7, "amount"))
            readonly property color c0: tint(0)
            readonly property color c1: tint(1)
            readonly property color c2: tint(2)
            readonly property color c3: tint(3)
            readonly property color c4: tint(4)
            readonly property color c5: tint(5)
            readonly property color c6: tint(6)
            readonly property color c7: tint(7)
            fragmentShader: "qrc:/openpresenter/shaders/mediafx.frag.qsb"
        }

        ShaderEffectSource {   // "Scale + Blur": blurred fill behind the fitted picture
            id: small
            anchors.fill: parent
            visible: false
            sourceItem: view.c.blur ? picture : null
            textureSize: Qt.size(240, 135)
        }
        MultiEffect {
            anchors.fill: parent; anchors.margins: -parent.width * 0.06
            source: small; visible: view.c.blur === true
            autoPaddingEnabled: false; blurEnabled: true; blur: 1; blurMax: 64; brightness: -0.1
        }

        Item {   // cropped, rotated and flipped picture
            id: cut
            width: view.sideways ? view.frame.height : view.frame.width
            height: view.sideways ? view.frame.width : view.frame.height
            x: view.frame.x + (view.frame.width - width) / 2; y: view.frame.y + (view.frame.height - height) / 2
            rotation: (view.c.rotation || 0) + (view.c.scaling === "custom" ? view.c.customRotation || 0 : 0)
            clip: view.c.crop === true
            transform: Scale { origin.x: cut.width / 2; origin.y: cut.height / 2; xScale: view.c.flipH ? -1 : 1; yScale: view.c.flipV ? -1 : 1 }
            Item {
                id: picture
                width: cut.width / (1 - view.crop.l - view.crop.r); height: cut.height / (1 - view.crop.t - view.crop.b)
                x: -view.crop.l * width; y: -view.crop.t * height
                Image {
                    id: img
                    anchors.fill: parent
                    visible: !view.video
                    source: view.video || !view.content ? "" : view.c.video ? view.poster : view.c.source || ""
                    asynchronous: true; mipmap: true
                    sourceSize.width: 1920
                    onStatusChanged: if (status === Image.Error) Notifications.unreadablePicture(source)
                    fillMode: Image.Stretch
                }
                Loader { anchors.fill: parent; active: !!view.generated.type; sourceComponent: GeneratedBackground { objectName: "generatedOnAir"; overPicture: true; recipe: view.generated } }   // over the still picture of it
                VideoOutput {
                    id: out
                    anchors.fill: parent
                    visible: view.video
                    fillMode: VideoOutput.Stretch
                }
            }
        }
    }
    Rectangle { anchors.fill: parent; color: "black"; visible: view.toBlack; opacity: 1 - view.level }
}
