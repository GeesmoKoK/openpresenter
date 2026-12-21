import QtQuick
import Ambon

// A stage screen (SPEC §4.10): the stage layout mapped to `screenUuid` (or `layout` when set),
// painted live by StageView; Screen Preview objects are live LayerStacks / nested stage views.
Rectangle {
    id: root
    property string screenUuid: { Screens.revision; return Screens.firstScreen("stage") }
    property string layout: ""
    property bool editing: false
    readonly property string layoutUuid: { Screens.revision; StageLayouts.revision; return layout || StageLayouts.layoutFor(screenUuid) }
    color: "black"

    StageView { id: view; anchors.fill: parent; layout: root.layoutUuid; editing: root.editing }
    Repeater {
        model: { StageLayouts.revision; return StageLayouts.elements(root.layoutUuid).filter(e => e.kind === "screen") }
        Item {
            readonly property real k: view.contentRect.width / 1920
            x: view.contentRect.x + modelData.x * k; y: view.contentRect.y + modelData.y * k
            width: modelData.w * k; height: modelData.h * k
            readonly property string target: modelData.screen || Screens.firstScreen("audience")
            readonly property bool targetStage: { Screens.revision; return Screens.screen(target).type === "stage" }
            LayerStack { anchors.fill: parent; visible: !parent.targetStage; screenUuid: parent.target; preview: true }
            StageView { anchors.fill: parent; visible: parent.targetStage && parent.target !== root.screenUuid; layout: StageLayouts.layoutFor(parent.target) }
        }
    }
}
