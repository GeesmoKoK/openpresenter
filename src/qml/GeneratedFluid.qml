import QtQuick

// The water of the "fluid" background and the colour in it, a step for every frame shown (fluid_common.glsl). Unlike the
// others it depends on what it was before: two screens do not show exactly the same eddies.
Item {
    id: root
    property var recipe
    property var colors
    property real time
    property real last: time
    property real tick: 0
    property real aspect
    readonly property var picture: ink
    readonly property int rounds: 14
    visible: false
    onTimeChanged: {
        tick = Math.max(0, Math.min(1 / 30, time - last)); last = time
        for (const s of [moved, gathered, settled, ink]) s.scheduleUpdate()
        for (let i = 0; i < rounds; ++i) presses.itemAt(i)?.result.scheduleUpdate()
    }
    component Step: ShaderEffect {
        property string file
        property var flow
        property var before
        readonly property real time: root.time * 0.8
        readonly property real tick: root.tick
        readonly property real aspect: root.aspect
        readonly property real size: root.recipe.size ?? 0.5
        readonly property real amount: root.recipe.amount ?? 0.5
        readonly property real seed: root.recipe.seed ?? 0
        readonly property size texel: Qt.size(1 / 228, 1 / 128)
        readonly property color c1: root.colors[0]
        readonly property color c2: root.colors[1]
        readonly property color c3: root.colors[2]
        readonly property color c4: root.colors[3]
        width: 228; height: 128
        blending: false
        fragmentShader: "qrc:/openpresenter/shaders/backgrounds/fluid_" + file + ".frag.qsb"
    }
    component Kept: ShaderEffectSource {   // recursive: a step that needs it before it is drawn again gets the one of the last frame
        width: sourceItem.width; height: sourceItem.height
        textureSize: Qt.size(width, height)
        format: ShaderEffectSource.RGBA16F
        live: false; smooth: true
    }
    Step { id: move; file: "move"; flow: settled }
    Kept { id: moved; sourceItem: move }
    Step { id: gather; file: "gather"; flow: moved; before: presses.count === root.rounds ? presses.itemAt(root.rounds - 1)?.result : null }
    Kept { id: gathered; sourceItem: gather }
    Repeater {
        id: presses
        model: root.rounds
        Item {
            required property int index
            readonly property var result: kept
            Step { id: press; file: "press"; before: index === 0 ? gathered : presses.itemAt(index - 1)?.result }
            Kept { id: kept; sourceItem: press; recursive: index === root.rounds - 1 }
        }
    }
    Step { id: settle; file: "settle"; flow: moved; before: presses.count === root.rounds ? presses.itemAt(root.rounds - 1)?.result : null }
    Kept { id: settled; sourceItem: settle; recursive: true }
    Step { id: dye; file: "dye"; width: 960; height: 540; flow: settled; before: ink }
    Kept { id: ink; sourceItem: dye; recursive: true }
}
