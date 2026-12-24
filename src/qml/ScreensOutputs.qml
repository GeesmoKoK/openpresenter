import QtQuick
import OpenPresenter

// Owns every output window (SPEC §4.1) and the output-system tool windows. Instantiate once in Main.
// Open a tool window from anywhere with Screens.openWindow(name).
Item {
    id: root
    Instantiator {
        model: outputs
        delegate: OutputWindow { required property var model; screenUuid: model.screen; outputIndex: model.output; display: model.display; keyOutput: model.isKey; visible: true }
    }
    ListModel { id: outputs }   // not the array itself: every window would be made again when one of them changes, on air too
    readonly property var wanted: Screens.outputWindows
    onWantedChanged: {
        const same = (o, w) => o.screen === w.screen && o.output === w.index && o.isKey === !!w.key
        for (let i = outputs.count - 1; i >= 0; --i) if (!wanted.some(w => same(outputs.get(i), w))) outputs.remove(i)
        for (const w of wanted) {
            let at = 0
            while (at < outputs.count && !same(outputs.get(at), w)) ++at
            if (at === outputs.count) outputs.append({ screen: w.screen, output: w.index, display: String(w.display || ""), isKey: !!w.key })
            else if (outputs.get(at).display !== String(w.display || "")) outputs.setProperty(at, "display", String(w.display || ""))
        }
    }
    property var windows: ({})
    readonly property var files: ({ screens: "ScreensWindow.qml", looks: "LooksWindow.qml", stageEditor: "StageEditor.qml",
                                    testPatterns: "ScreensTestPatternsWindow.qml", masks: "ScreensMasksWindow.qml", transitions: "TransitionWindow.qml", capture: "CaptureWindow.qml" })
    function open(name) {
        const parts = name.split(":"), key = parts[0]
        if (!files[key]) return
        let w = windows[key]
        if (!w) {
            const c = Qt.createComponent(files[key])
            if (c.status !== Component.Ready) { console.warn(c.errorString()); return }
            w = c.createObject(root)
            windows[key] = w
        }
        if (key === "transitions" && parts.length > 1) { const cues = parts.length > 2 ? parts[2].split(",").map(Number) : []; w.which = parts[1]; w.slides.set(App.selectedPath, cues.length ? cues[0] : -1, cues) }
        w.show(); w.raise(); w.requestActivate()
    }
    Connections { target: Screens; function onWindowRequested(name) { root.open(name) } }
    CaptureSource {}
    ScreensFindMouse { anchors.fill: parent }
}
