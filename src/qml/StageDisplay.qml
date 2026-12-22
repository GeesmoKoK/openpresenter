import QtQuick
import OpenPresenter

// A stage screen (SPEC §4.10): the stage layout mapped to `screenUuid` (or `layout` when set),
// painted live by StageView; Screen Preview objects are live LayerStacks / nested stage views.
Rectangle {
    id: root
    property string screenUuid: { if (Screens.revision < 0) return undefined; return Screens.firstScreen("stage") }
    property string layout: ""
    property bool editing: false
    readonly property string layoutUuid: { if (Screens.revision < 0) return undefined; if (StageLayouts.revision < 0) return undefined; return layout || StageLayouts.layoutFor(screenUuid) }
    color: "black"

    StageView { id: view; anchors.fill: parent; layout: root.layoutUuid; editing: root.editing }
    Repeater {
        model: { if (StageLayouts.revision < 0) return undefined; return StageLayouts.elements(root.layoutUuid).filter(e => e.kind === "screen") }
        Item {
            readonly property real k: view.contentRect.width / 1920
            x: view.contentRect.x + modelData.x * k; y: view.contentRect.y + modelData.y * k
            width: modelData.w * k; height: modelData.h * k
            visible: !modelData.hidden; opacity: modelData.opacity; rotation: modelData.rotation
            readonly property string target: modelData.screen || Screens.firstScreen("audience")
            readonly property bool targetStage: { if (Screens.revision < 0) return undefined; return Screens.screen(target).type === "stage" }
            LayerStack { anchors.fill: parent; visible: !parent.targetStage; screenUuid: parent.target; preview: true }
            Rectangle { z: 1; visible: modelData.border > 0; anchors.fill: parent; anchors.margins: -border.width / 2; color: "transparent"; border.color: modelData.borderColor; border.width: Math.max(1, modelData.border * parent.k) }
            StageView { anchors.fill: parent; visible: parent.targetStage && parent.target !== root.screenUuid; layout: StageLayouts.layoutFor(parent.target) }
        }
    }
}
