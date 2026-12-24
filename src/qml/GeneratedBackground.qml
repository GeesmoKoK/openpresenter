import QtQuick
import OpenPresenter

// A background drawn by the graphics card while it is shown (Backgrounds.read). All of them follow one clock.
Item {
    id: root
    property var recipe: ({})
    property bool running: true
    readonly property var colors: recipe.colors || ["black", "black", "black", "black"]
    property real now: Backgrounds.seconds()
    property bool overPicture: false     // its still picture is under it
    property real begun: 0
    readonly property real grown: recipe.type === "fluid" ? Math.max(0, Math.min(1, (now - begun) / 5)) : 1   // the fluid starts with nothing in it
    readonly property bool counted: visible && running && !!Window.window && Window.window.visible
    property bool counts: false
    function count(on) {
        if (on === counts) return
        counts = on
        Backgrounds.use(on)
        if (on) { now = Backgrounds.seconds(); begun = Math.min(begun, now) }   // the clock may have started again just now
    }
    onCountedChanged: count(counted)
    Component.onCompleted: count(counted)
    Component.onDestruction: count(false)
    FrameAnimation { running: root.counted && root.recipe.speed > 0; onTriggered: root.now = Backgrounds.seconds() }
    Loader {
        id: fluid
        onLoaded: root.begun = root.now = Backgrounds.seconds()
        active: root.recipe.type === "fluid"
        sourceComponent: GeneratedFluid { recipe: root.recipe; colors: root.colors; time: root.now * (root.recipe.speed ?? 1); aspect: effect.aspect }
    }
    ShaderEffect {
        id: effect
        readonly property int share: root.recipe.soft && root.width > 960 ? 2 : 1
        anchors.fill: parent
        visible: !!root.recipe.type
        opacity: root.overPicture ? root.grown * root.grown : 1
        layer.enabled: share > 1; layer.smooth: true
        layer.textureSize: Qt.size(Math.ceil(width / share), Math.ceil(height / share))
        readonly property var dye: fluid.item ? fluid.item.picture : null
        readonly property real time: root.now * (root.recipe.speed ?? 1)
        readonly property real aspect: width / Math.max(1, height)
        readonly property real size: root.recipe.size ?? 0.5
        readonly property real amount: root.recipe.amount ?? 0.5
        readonly property real dim: root.recipe.dim ?? 0
        readonly property real seed: root.recipe.seed ?? 0
        readonly property color c1: root.colors[0]
        readonly property color c2: root.colors[1]
        readonly property color c3: root.colors[2]
        readonly property color c4: root.colors[3]
        fragmentShader: root.recipe.type ? "qrc:/openpresenter/shaders/backgrounds/bg_" + root.recipe.type + ".frag.qsb" : ""
    }
}
