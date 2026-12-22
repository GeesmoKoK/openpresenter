import QtQuick
import OpenPresenter

// The screen being captured, drawn at the capture size only while capturing. The parent is transparent and not part of
// what the user sees; Capture grabs the child.
// ponytail: rendered by the main window, so a minimised window stops the picture. An off-screen QQuickRenderControl would not.
Item {
    opacity: 0
    enabled: false
    Loader {
        active: Capture.active
        sourceComponent: Item {
            width: Capture.settings.width; height: Capture.settings.height
            readonly property bool stage: Screens.screen(Capture.settings.screen).type === "stage"
            LayerStack { anchors.fill: parent; visible: !parent.stage; screenUuid: Capture.settings.screen }
            StageDisplay { anchors.fill: parent; visible: parent.stage; screenUuid: parent.stage ? Capture.settings.screen : "" }
            Component.onCompleted: Capture.setSource(this)
        }
    }
}
