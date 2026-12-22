import QtQuick
import QtQuick.Window
import OpenPresenter

// One output of a screen (SPEC §4.1): fullscreen on a physical display, or a Windowed Output.
// Shows the screen's sub-rect (grouped / edge blend), with rotation, corner pin, colour adjust and edge-blend ramps.
Window {
    id: w
    property string screenUuid
    property int outputIndex: -1        // -1 = whole screen (windowed output)
    property string display             // QScreen name
    property bool windowed: outputIndex < 0
    property bool keyOutput: false      // alpha-key signal of this output, on its key display
    readonly property int alphaMode: windowed ? 1 : (out.alphaMode || 1)   // Screen.AlphaSettings.Mode: 1 off, 2 premultiplied, 3 straight
    readonly property int effectMode: keyOutput ? 2 : alphaMode === 3 ? 1 : 0
    function level(v) { return v === undefined ? 1 : v }
    readonly property bool adjusted: level(out.gamma) !== 1 || level(out.contrast) !== 1 || level(out.red) !== 1 || level(out.green) !== 1
                                     || level(out.blue) !== 1 || (out.brightness || 0) !== 0 || (out.blackLevel || 0) !== 0
    readonly property var scr: { if (Screens.revision < 0) return undefined; return Screens.screen(screenUuid) }
    readonly property bool stage: scr.type === "stage"
    readonly property var out: scr.outputs && outputIndex >= 0 ? scr.outputs[outputIndex] : ({ ux: 0, uy: 0, uw: 1, uh: 1, gamma: 1, blackLevel: 0, brightness: 0, contrast: 1, rotation: 0, cornerPin: false })
    readonly property var targetScreen: { const s = Qt.application.screens; for (let i = 0; i < s.length; ++i) if (s[i].name === display) return s[i]; return null }

    screen: windowed ? null : targetScreen
    x: targetScreen && !windowed ? targetScreen.virtualX : 120
    y: targetScreen && !windowed ? targetScreen.virtualY : 120
    width: !windowed && targetScreen ? targetScreen.width : 960
    height: !windowed && targetScreen ? targetScreen.height : Math.round(960 * (scr.height || 1080) / (scr.width || 1920))
    flags: windowed ? Qt.Window : (Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint)
    visibility: windowed ? Window.Windowed : Window.FullScreen
    color: "black"
    title: (scr.name || "") + (windowed ? " — " + qsTr("Windowed Output") : "")
    Component.onCompleted: KeyMap.attachOutput(w)   // the show keys work from here too
    // deferred: quitting also closes every window, and must not forget which outputs were open
    onClosing: if (windowed) { const u = screenUuid; Qt.callLater(() => Screens.toggleWindowedOutput(u)) }

    Item {
        id: content
        anchors.fill: parent
        layer.enabled: w.effectMode > 0 || w.adjusted
        layer.effect: ShaderEffect {
            property real gamma: w.out.gamma || 1
            property real blackLevel: w.out.blackLevel || 0
            property real brightness: w.out.brightness || 0
            property real contrast: w.out.contrast === undefined ? 1 : w.out.contrast
            property real mode: w.effectMode
            property vector3d levels: Qt.vector3d(w.level(w.out.red), w.level(w.out.green), w.level(w.out.blue))
            fragmentShader: "qrc:/openpresenter/shaders/output.frag.qsb"
        }
        rotation: w.out.rotation || 0
        transform: Matrix4x4 { matrix: w.out.cornerPin ? w.homography(content.width, content.height) : Qt.matrix4x4() }

        // the screen canvas, offset so this output shows only its unit rect
        Item {
            readonly property real cw: content.width / (w.out.uw || 1)
            readonly property real ch: content.height / (w.out.uh || 1)
            x: -(w.out.ux || 0) * cw; y: -(w.out.uy || 0) * ch; width: cw; height: ch
            LayerStack { anchors.fill: parent; visible: !w.stage; screenUuid: w.screenUuid; keyed: w.alphaMode > 1 }
            StageDisplay { anchors.fill: parent; visible: w.stage; screenUuid: w.screenUuid }
        }
        // edge-blend ramps (overlap with the neighbour projectors)
        Repeater {
            model: w.scr.arrangement === "edgeblend" && w.outputIndex >= 0 ? [-1, 1] : []
            Rectangle {
                readonly property int side: modelData
                readonly property var blend: (w.scr.blends || [])[side < 0 ? w.outputIndex - 1 : w.outputIndex]
                readonly property real px: blend ? blend.width * content.width / (w.out.width || 1920) : 0
                visible: !!blend
                width: px; height: content.height
                x: side < 0 ? 0 : content.width - px
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: Qt.rgba(0, 0, 0, side < 0 ? w.ramp(1, blend) : w.ramp(0, blend)) }
                    GradientStop { position: 0.25; color: Qt.rgba(0, 0, 0, side < 0 ? w.ramp(0.75, blend) : w.ramp(0.25, blend)) }
                    GradientStop { position: 0.5; color: Qt.rgba(0, 0, 0, w.ramp(0.5, blend)) }
                    GradientStop { position: 0.75; color: Qt.rgba(0, 0, 0, side < 0 ? w.ramp(0.25, blend) : w.ramp(0.75, blend)) }
                    GradientStop { position: 1; color: Qt.rgba(0, 0, 0, side < 0 ? w.ramp(0, blend) : w.ramp(1, blend)) }
                }
            }
        }
    }
    ScreensFindMouse { anchors.fill: parent }

    // overlap position t (0 = inner edge, 1 = outer edge) -> darkness of the ramp
    function ramp(t, b) {
        if (!b) return 0
        const k = b.mode === 0 ? t : b.mode === 1 ? t * t * (3 - 2 * t) : t * t
        return Math.max(0, Math.min(1, Math.pow(k, 1 / Math.max(0.1, b.radius)) * b.intensity))
    }
    // unit-square -> corner-pinned quad homography in item pixels
    function homography(W, H) {
        const o = w.out
        const x0 = o.tlx * W, y0 = o.tly * H, x1 = o.trx * W, y1 = o.try * H, x2 = o.brx * W, y2 = o.bry * H, x3 = o.blx * W, y3 = o.bly * H
        const dx1 = x1 - x2, dx2 = x3 - x2, dx3 = x0 - x1 + x2 - x3, dy1 = y1 - y2, dy2 = y3 - y2, dy3 = y0 - y1 + y2 - y3
        let a, b, c = x0, d, e, f = y0, g = 0, h = 0
        if (Math.abs(dx3) < 1e-9 && Math.abs(dy3) < 1e-9) { a = x1 - x0; b = x3 - x0; d = y1 - y0; e = y3 - y0 }
        else {
            const den = dx1 * dy2 - dx2 * dy1
            g = (dx3 * dy2 - dx2 * dy3) / den; h = (dx1 * dy3 - dx3 * dy1) / den
            a = x1 - x0 + g * x1; b = x3 - x0 + h * x3; d = y1 - y0 + g * y1; e = y3 - y0 + h * y3
        }
        return Qt.matrix4x4(a / W, b / H, 0, c, d / W, e / H, 0, f, 0, 0, 1, 0, g / W, h / H, 0, 1)
    }
}
