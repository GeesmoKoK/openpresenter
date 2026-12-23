import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import OpenPresenter

// Props Editor (More ▸ Props Editor, SPEC §3.5/§4.7): the slide editor on the props document
// (one slide per prop) plus prop options. Edits flow back into Configuration/Props.
ShowControlsWindow {
    id: win
    property string propUuid
    readonly property var prop: { if (!Props.list) return null; return Props.allProps.find(p => p.index === editor.cue) || null }
    property string prevPath
    property int prevCue: -1
    width: 1280; height: 800
    title: qsTr("Props Editor") + (prop ? " — " + prop.name : "")
    color: Theme.window

    function editCommand(c) { editor.command(c) }
    function add() { editor.cue = Props.indexOf(Props.add()) }
    function remove(i) {
        const p = Props.allProps.find(p => p.index === i)
        if (p) { deleteDialog.target = p.uuid; deleteDialog.open() }
    }
    Dialog {
        id: deleteDialog
        objectName: "propEditorDelete"
        property string target
        title: qsTr("Delete “%1”?").arg(Theme.plain((Props.allProps.find(p => p.uuid === target) || {}).name || ""))
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Yes | Dialog.Cancel
        Text { text: qsTr("This cannot be undone."); color: Theme.text }
        onAccepted: { const i = Props.indexOf(target); Props.remove(target); editor.cue = Math.min(i, Props.allProps.length - 1) }
    }
    modality: Qt.ApplicationModal   // EditorOps (the edited document) is shared with the main editor
    Component.onCompleted: { const i = Props.indexOf(propUuid); if (i >= 0) editor.cue = i }
    onClosing: { EditorOps.path = prevPath; EditorOps.cue = prevCue; win.destroy() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 36; color: Theme.toolbar
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                spacing: 6
                Button { text: qsTr("New Prop"); font.pixelSize: Theme.small; implicitHeight: 24; onClicked: win.add() }
                Text { text: qsTr("Name"); color: Theme.textDim; font.pixelSize: Theme.small }
                ShowControlsField { implicitWidth: 180; implicitHeight: 24; font.pixelSize: Theme.small; enabled: !!win.prop; owner: win.prop ? win.prop.uuid : ""; value: win.prop ? win.prop.name : ""; onEditingFinished: Props.rename(win.prop.uuid, text) }
                ShowControlsCheck { id: ac; text: qsTr("Auto Clear"); font.pixelSize: Theme.small; enabled: !!win.prop; checked: win.prop ? win.prop.autoClear : false; onToggled: Props.setAutoClear(win.prop.uuid, checked, Number(dur.text)) }
                ShowControlsField { id: dur; implicitWidth: 50; enabled: ac.checked; validator: DoubleValidator { bottom: 0.1 }
                        owner: win.prop ? win.prop.uuid : ""; value: win.prop && win.prop.autoClearDuration > 0 ? win.prop.autoClearDuration : 10
                        onEditingFinished: Props.setAutoClear(win.prop.uuid, ac.checked, Number(text)) }
                Text { text: qsTr("sec"); color: Theme.textDim; font.pixelSize: Theme.small }
                Item { Layout.fillWidth: true }
                Button { text: win.prop && win.prop.active ? qsTr("Hide") : qsTr("Show"); font.pixelSize: Theme.small; implicitHeight: 24; enabled: !!win.prop; onClicked: Props.toggle(win.prop.uuid) }
                Button { text: qsTr("Delete"); font.pixelSize: Theme.small; implicitHeight: 24; enabled: !!win.prop; onClicked: win.remove(editor.cue) }
            }
        }
        EditorView {
            id: editor
            Layout.fillWidth: true; Layout.fillHeight: true
            path: Props.renderPath
            ownSlides: ({ add: win.add, remove: win.remove,
                          duplicate: (i) => { const p = Props.allProps.find(p => p.index === i); if (p) editor.cue = Props.indexOf(Props.duplicate(p.uuid)) } })
        }
    }
}
