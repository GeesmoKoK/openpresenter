import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Free-form mask editor (More ▸ Masks Editor, SPEC §4.5): the slide editor on one mask. Edits reach the screens at once.
ScreensToolWindow {
    id: win
    property string mask
    property string prevPath: EditorOps.path
    property int prevCue: EditorOps.cue
    width: 1280; height: 800
    title: qsTr("Mask Editor")
    modality: Qt.ApplicationModal          // EditorOps (the edited document) is shared with the main editor
    Component.onCompleted: { prevPath = EditorOps.path; prevCue = EditorOps.cue; editor.path = Screens.editMask(mask); editor.cue = 0 }
    onClosing: { EditorOps.path = prevPath; EditorOps.cue = prevCue; win.destroy() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Text { Layout.margins: 8; text: qsTr("Everything the shapes cover is hidden on the screen. The empty part stays visible."); color: Theme.textDim; font.pixelSize: Theme.small }
        EditorView { id: editor; Layout.fillWidth: true; Layout.fillHeight: true }
    }
}
