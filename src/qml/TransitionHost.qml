import QtQuick

// Two-slot transition player (SPEC §3.7): when `content` changes, the new content is loaded into
// the idle slot and animated in with `transition` ({type, duration, direction}, see Transitions).
// `delegate` items must declare `property var content`.
Item {
    id: host
    property var content: null
    property var transition: ({ type: "dissolve", duration: 0.5 })
    property var resolver: null            // optional function(newContent, oldContent) -> transition
    property Component delegate
    property var identity: null            // optional function(content) -> key: same key = same content, updated in place
    property real progress: 1
    property int front: 0
    property var shown: null
    property var active: ({ type: "cut", duration: 0, direction: "" })
    property bool keepOld: false           // the Transitions window scrubs back and forth after the end
    property bool instantStart: false      // content that is there from the beginning does not play
    property var prior: null               // what "shown" replaced
    readonly property bool arriving: prior === null      // nothing before it: effects that uncover it have to bring it in
    readonly property bool leaving: shown === null       // nothing after it: effects that cover it have to take it away
    readonly property int shaderMode: ["", "blur", "ripple", "mosaic", "pageCurl", "swap", "doorway", "lightLeak"].indexOf(active.type || "-")
    clip: true

    component Slot: Item {
        id: slot
        property var content: null
        property real cx: 0; property real cy: 0; property real cw: host.width; property real ch: host.height
        property real tx: 0; property real ty: 0; property real sc: 1; property real rot: 0
        property bool vertical: false
        x: cx + tx; y: cy + ty; width: cw; height: ch
        clip: cw < host.width || ch < host.height
        scale: sc
        transform: Rotation { origin.x: host.width / 2 - slot.cx; origin.y: host.height / 2 - slot.cy; axis { x: slot.vertical ? 1 : 0; y: slot.vertical ? 0 : 1; z: 0 } angle: slot.rot }
        visible: opacity > 0.001 && content !== null
        Loader {
            x: -slot.cx; y: -slot.cy; width: host.width; height: host.height
            sourceComponent: host.delegate
            onLoaded: item.content = Qt.binding(() => slot.content)
        }
        function reset() { cx = 0; cy = 0; cw = Qt.binding(() => host.width); ch = Qt.binding(() => host.height); tx = 0; ty = 0; sc = 1; rot = 0; opacity = 1 }
    }

    Slot { id: s0 }
    Slot { id: s1; opacity: 0 }

    // pixel-level transitions: both slots go through a shader while the change runs
    readonly property bool bending: shaderMode > 0 && progress < 1
    ShaderEffectSource { id: tex0; sourceItem: host.bending ? s0 : null; hideSource: host.bending; visible: false; width: host.width; height: host.height }
    ShaderEffectSource { id: tex1; sourceItem: host.bending ? s1 : null; hideSource: host.bending; visible: false; width: host.width; height: host.height }
    ShaderEffect {
        anchors.fill: parent
        visible: host.bending
        z: 3
        readonly property bool uncurl: host.active.type === "pageCurl" && host.arriving   // the new page is laid down
        readonly property var from: (host.front === 0) !== uncurl ? tex1 : tex0
        readonly property var to: (host.front === 0) !== uncurl ? tex0 : tex1
        readonly property real progress: uncurl ? 1 - host.progress : host.progress
        readonly property real mode: host.shaderMode
        readonly property real aspect: host.width / Math.max(1, host.height)
        readonly property vector2d dir: { const d = host.vectorOf(host.active.direction || "left"); return Qt.vector2d(d.x, d.y) }
        fragmentShader: "qrc:/openpresenter/shaders/transition.frag.qsb"
    }
    Rectangle {   // Fade Through Color
        anchors.fill: parent; z: 2
        visible: host.active.type === "fade" && host.progress < 1
        color: host.active.color || "black"
        opacity: 1 - Math.abs(2 * host.progress - 1)
    }

    readonly property Item inSlot: front === 0 ? s0 : s1
    readonly property Item outSlot: front === 0 ? s1 : s0

    function same(a, b) { return JSON.stringify(a) === JSON.stringify(b) }

    property bool ready: false
    onContentChanged: if (ready) swap()
    Component.onCompleted: { ready = true; swap(instantStart) }
    function swap(instant) {
        if (identity ? identity(host.content) === identity(host.shown) : same(host.content, host.shown)) {
            if (identity && inSlot) { host.shown = host.content; inSlot.content = host.content }
            return
        }
        const old = host.shown
        const turnedBack = anim.running && same(host.content, host.prior)
        host.prior = old
        host.shown = host.content
        const t = instant ? null : host.resolver ? host.resolver(host.content, old) : host.transition
        // a dissolve that is turned back half way goes on from where it is
        const start = turnedBack && host.active.type === "dissolve" && t && t.type === "dissolve" ? 1 - host.progress : 0
        host.active = t || { type: "cut", duration: 0 }
        anim.stop()
        host.front = 1 - host.front
        inSlot.content = host.content
        inSlot.z = 1; outSlot.z = 0
        if (host.active.type === "reveal") { inSlot.z = 0; outSlot.z = 1 }
        host.progress = start
        apply(start)
        const ms = Math.max(0, (host.active.duration || 0) * 1000)
        if (host.active.type === "cut" || ms === 0) { host.progress = 1; if (!keepOld) outSlot.content = null; return }
        anim.from = start
        anim.duration = ms * (1 - start)
        anim.start()
    }
    onProgressChanged: apply(progress)
    NumberAnimation { id: anim; target: host; property: "progress"; from: 0; to: 1; easing.type: Easing.InOutQuad; onFinished: if (!host.keepOld) host.outSlot.content = null }

    function vectorOf(d) {
        return { x: d.indexOf("left") >= 0 || d.indexOf("Left") >= 0 ? -1 : (d.indexOf("right") >= 0 || d.indexOf("Right") >= 0 ? 1 : 0),
                 y: d.indexOf("up") >= 0 || d.indexOf("top") >= 0 ? -1 : (d.indexOf("down") >= 0 || d.indexOf("bottom") >= 0 ? 1 : 0) }
    }
    // the share k of a slot is visible, growing towards (dx, dy)
    function wipe(s, k, dx, dy) {
        if (dx !== 0) { s.cw = host.width * k; s.cx = dx < 0 ? host.width - s.cw : 0 }
        if (dy !== 0) { s.ch = host.height * k; s.cy = dy < 0 ? host.height - s.ch : 0 }
    }
    function apply(p) {
        const i = inSlot, o = outSlot, W = host.width, H = host.height
        const v = vectorOf(host.active.direction || "left"), dx = v.x, dy = v.y
        i.reset(); o.reset()
        i.vertical = o.vertical = dx === 0
        switch (host.active.type) {
        case "cut": i.opacity = 1; o.opacity = 0; break
        case "fade": o.opacity = p < 0.5 ? 1 : 0; i.opacity = 1 - o.opacity; break   // hidden by the colour half way
        case "push": i.tx = -dx * W * (1 - p); i.ty = -dy * H * (1 - p); o.tx = dx * W * p; o.ty = dy * H * p; break
        case "cube": i.tx = -dx * W * (1 - p); i.ty = -dy * H * (1 - p); o.tx = dx * W * p; o.ty = dy * H * p
                     i.rot = (dx || dy) * 35 * (1 - p); o.rot = -(dx || dy) * 35 * p; break
        case "moveIn":
            if (host.leaving) { o.tx = dx * W * p; o.ty = dy * H * p } else { i.tx = -dx * W * (1 - p); i.ty = -dy * H * (1 - p) }
            break
        case "reveal":
            if (host.arriving) wipe(i, p, dx, dy); else { o.tx = dx * W * p; o.ty = dy * H * p }
            break
        case "wipe": if (host.leaving) wipe(o, 1 - p, -dx, -dy); else wipe(i, p, dx, dy); break
        case "iris": { const s = host.leaving ? o : i, k = host.leaving ? 1 - p : p; s.cw = W * k; s.ch = H * k; s.cx = (W - s.cw) / 2; s.cy = (H - s.ch) / 2; break }
        case "zoomIn": i.sc = 0.3 + 0.7 * p; i.opacity = p; o.opacity = 1 - p; break
        case "zoomOut": o.sc = 1 + 0.6 * p; o.opacity = 1 - p; i.opacity = p; break
        case "flip":
            if (p < 0.5) { o.rot = 180 * p * (dx || dy || 1); i.opacity = 0 }
            else { i.rot = -90 * (1 - (p - 0.5) * 2) * (dx || dy || 1); o.opacity = 0 }
            break
        default: if (host.shaderMode <= 0) { i.opacity = p; o.opacity = 1 - p }   // dissolve
        }
        if (p >= 1) o.opacity = 0
    }
}
