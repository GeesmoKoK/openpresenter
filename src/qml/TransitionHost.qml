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
    property real progress: 1
    property int front: 0
    property var shown: null
    property var active: ({ type: "cut", duration: 0, direction: "" })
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

    readonly property Item inSlot: front === 0 ? s0 : s1
    readonly property Item outSlot: front === 0 ? s1 : s0

    function same(a, b) { return JSON.stringify(a) === JSON.stringify(b) }

    property bool ready: false
    onContentChanged: if (ready) swap()
    Component.onCompleted: { ready = true; swap() }
    function swap() {
        if (same(host.content, host.shown)) return
        const old = host.shown
        host.shown = host.content
        const t = host.resolver ? host.resolver(host.content, old) : host.transition
        host.active = t || { type: "cut", duration: 0 }
        anim.stop()
        host.front = 1 - host.front
        inSlot.content = host.content
        inSlot.z = 1; outSlot.z = 0
        if (host.active.type === "reveal") { inSlot.z = 0; outSlot.z = 1 }
        host.progress = 0
        apply(0)
        const ms = Math.max(0, (host.active.duration || 0) * 1000)
        if (host.active.type === "cut" || ms === 0) { host.progress = 1; return }
        anim.duration = ms
        anim.start()
    }
    onProgressChanged: apply(progress)
    NumberAnimation { id: anim; target: host; property: "progress"; from: 0; to: 1; easing.type: Easing.InOutQuad; onFinished: host.outSlot.content = null }

    function apply(p) {
        const i = inSlot, o = outSlot, W = host.width, H = host.height
        const d = host.active.direction || "left"
        const dx = d.indexOf("left") >= 0 || d.indexOf("Left") >= 0 ? -1 : (d.indexOf("right") >= 0 || d.indexOf("Right") >= 0 ? 1 : 0)
        const dy = d.indexOf("up") >= 0 || d.indexOf("top") >= 0 ? -1 : (d.indexOf("down") >= 0 || d.indexOf("bottom") >= 0 ? 1 : 0)
        i.reset(); o.reset()
        i.vertical = o.vertical = dx === 0
        switch (host.active.type) {
        case "cut": i.opacity = 1; o.opacity = 0; break
        case "fade": o.opacity = Math.max(0, 1 - 2 * p); i.opacity = Math.max(0, 2 * p - 1); break
        case "push": i.tx = -dx * W * (1 - p); i.ty = -dy * H * (1 - p); o.tx = dx * W * p; o.ty = dy * H * p; break
        case "cube": i.tx = -dx * W * (1 - p); i.ty = -dy * H * (1 - p); o.tx = dx * W * p; o.ty = dy * H * p
                     i.rot = (dx || dy) * 35 * (1 - p); o.rot = -(dx || dy) * 35 * p; break
        case "moveIn": i.tx = -dx * W * (1 - p); i.ty = -dy * H * (1 - p); break
        case "reveal": o.tx = dx * W * p; o.ty = dy * H * p; break
        case "wipe":
            if (dx !== 0) { i.cw = W * p; i.cx = dx < 0 ? W - i.cw : 0 }
            if (dy !== 0) { i.ch = H * p; i.cy = dy < 0 ? H - i.ch : 0 }
            break
        case "iris": i.cw = W * p; i.ch = H * p; i.cx = (W - i.cw) / 2; i.cy = (H - i.ch) / 2; break
        case "zoomIn": i.sc = 0.3 + 0.7 * p; i.opacity = p; o.opacity = 1 - p; break
        case "zoomOut": o.sc = 1 + 0.6 * p; o.opacity = 1 - p; i.opacity = p; break
        case "flip":
            if (p < 0.5) { o.rot = 180 * p * (dx || dy || 1); i.opacity = 0 }
            else { i.rot = -90 * (1 - (p - 0.5) * 2) * (dx || dy || 1); o.opacity = 0 }
            break
        default: i.opacity = p; o.opacity = 1 - p   // dissolve, blur dissolve
        }
        if (p >= 1) o.opacity = 0
    }
}
