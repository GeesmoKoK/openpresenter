import QtQuick
import OpenPresenter

// Test pattern renderer (SPEC §4.26). Settings come from Screens.testPattern:
// type: colorBars | grayScale | blendGrid | focus | lines | black | white | customColor | text | videoSync | bounce | radar
Rectangle {
    id: root
    property string screenName
    readonly property var tp: Screens.testPattern
    readonly property string type: tp.type || "colorBars"
    readonly property real intensity: tp.intensity === undefined ? 1 : tp.intensity
    color: type === "white" ? Qt.rgba(intensity, intensity, intensity, 1)
         : type === "customColor" ? (tp.color || "red")
         : type === "blendGrid" && tp.invert ? "white" : "black"

    Row {   // SMPTE-style bars
        anchors.fill: parent
        visible: root.type === "colorBars"
        Repeater {
            model: ["#C0C0C0", "#C0C000", "#00C0C0", "#00C000", "#C000C0", "#C00000", "#0000C0"]
            Rectangle { width: root.width / 7; height: root.height * 0.75; color: modelData }
        }
    }
    Row {
        y: root.height * 0.75; width: parent.width; height: parent.height * 0.25
        visible: root.type === "colorBars"
        Repeater {
            model: ["#00214C", "#FFFFFF", "#32006A", "#131313", "#090909", "#131313", "#1D1D1D"]
            Rectangle { width: root.width / 7; height: parent.height; color: modelData }
        }
    }
    Row {
        anchors.fill: parent
        visible: root.type === "grayScale"
        Repeater { model: 11; Rectangle { width: root.width / 11; height: root.height; color: Qt.rgba(index / 10, index / 10, index / 10, 1) } }
    }
    Canvas {
        id: canvas
        anchors.fill: parent
        visible: ["blendGrid", "focus", "lines", "radar"].indexOf(root.type) >= 0
        property real angle: 0
        onPaint: {
            const c = getContext("2d"), W = width, H = height
            c.reset()
            const fg = root.tp.invert ? "black" : "white"
            c.strokeStyle = fg; c.lineWidth = 1
            if (root.type === "blendGrid") {
                const s = Math.max(10, (root.tp.gridSpacing || 100) * W / 1920)
                if (root.tp.drawGrid !== false) {
                    c.beginPath()
                    for (let x = 0; x <= W; x += s) { c.moveTo(x + .5, 0); c.lineTo(x + .5, H) }
                    for (let y = 0; y <= H; y += s) { c.moveTo(0, y + .5); c.lineTo(W, y + .5) }
                    c.stroke()
                }
                if (root.tp.drawCircles !== false) {
                    c.beginPath(); c.arc(W / 2, H / 2, H * 0.45, 0, Math.PI * 2); c.stroke()
                    for (const [cx, cy] of [[H * .15, H * .15], [W - H * .15, H * .15], [H * .15, H * .85], [W - H * .15, H * .85]]) { c.beginPath(); c.arc(cx, cy, H * .12, 0, Math.PI * 2); c.stroke() }
                }
                if (root.tp.drawLines !== false) { c.beginPath(); c.moveTo(0, 0); c.lineTo(W, H); c.moveTo(W, 0); c.lineTo(0, H); c.stroke() }
            } else if (root.type === "focus") {
                for (let i = 0; i < 72; ++i) {
                    c.fillStyle = i % 2 ? "black" : "white"
                    c.beginPath(); c.moveTo(W / 2, H / 2)
                    c.arc(W / 2, H / 2, H * 0.48, i * Math.PI / 36, (i + 1) * Math.PI / 36); c.closePath(); c.fill()
                }
            } else if (root.type === "lines") {
                c.beginPath()
                for (let x = 0; x < W; x += 2) { c.moveTo(x + .5, 0); c.lineTo(x + .5, H / 2) }
                for (let y = H / 2; y < H; y += 2) { c.moveTo(0, y + .5); c.lineTo(W, y + .5) }
                c.stroke()
            } else if (root.type === "radar") {
                c.strokeStyle = "#2BD45A"
                for (let r = 1; r <= 4; ++r) { c.beginPath(); c.arc(W / 2, H / 2, H * 0.12 * r, 0, Math.PI * 2); c.stroke() }
                c.lineWidth = 3; c.beginPath(); c.moveTo(W / 2, H / 2)
                c.lineTo(W / 2 + Math.cos(angle) * H * 0.48, H / 2 + Math.sin(angle) * H * 0.48); c.stroke()
            }
        }
        onWidthChanged: requestPaint()
        Connections { target: Screens; function onTestPatternChanged() { canvas.requestPaint() } }
        Timer { running: root.visible && root.type === "radar"; interval: 33; repeat: true; onTriggered: { canvas.angle += 0.05; canvas.requestPaint() } }
    }
    Text {
        anchors.centerIn: parent
        visible: root.type === "text" || root.type === "colorBars" || root.type === "grayScale"
        textFormat: Text.PlainText; text: root.type === "text" ? (root.tp.text || "") : root.screenName
        color: "white"; style: Text.Outline; styleColor: "black"
        font.pixelSize: root.height * (root.type === "text" ? 0.1 : 0.06); font.bold: true
    }
    // audio/video sync: white flash once per second with a frame counter
    Rectangle {
        id: flash
        anchors.centerIn: parent
        width: parent.height * 0.4; height: width; radius: width / 2
        visible: root.type === "videoSync"
        property int frame: 0
        color: frame < 3 ? "white" : "#202020"
        Timer { running: root.visible && root.type === "videoSync"; interval: 1000 / 30; repeat: true; onTriggered: flash.frame = (flash.frame + 1) % 30 }
        Text { anchors.centerIn: parent; text: flash.frame; color: "#808080"; font.pixelSize: parent.height * 0.3 }
    }
    // bouncing square (stand-in for a logo bounce)
    Rectangle {
        id: bounce
        visible: root.type === "bounce"
        width: root.height * 0.15; height: width; color: Theme.select
        property real vx: 4; property real vy: 3
        Timer {
            running: root.visible && root.type === "bounce"; interval: 16; repeat: true
            onTriggered: {
                bounce.x += bounce.vx * root.width / 960; bounce.y += bounce.vy * root.width / 960
                if (bounce.x < 0 || bounce.x + bounce.width > root.width) bounce.vx = -bounce.vx
                if (bounce.y < 0 || bounce.y + bounce.height > root.height) bounce.vy = -bounce.vy
            }
        }
    }
}
