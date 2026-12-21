import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Ambon

// Props Editor (More ▸ Props Editor, SPEC §3.5/§4.7): the slide editor on the props document
// (one slide per prop) plus prop options. Edits flow back into Configuration/Props.
Window {
    id: win
    property string propUuid
    readonly property var prop: { Props.list; return Props.allProps.find(p => p.index === editor.cue) || null }
    property string prevPath
    property int prevCue: -1
    width: 1280; height: 800
    title: qsTr("Props Editor") + (prop ? " — " + prop.name : "")
    color: Theme.window

    Component.onCompleted: { prevPath = EditorOps.path; prevCue = EditorOps.cue; const i = Props.indexOf(propUuid); if (i >= 0) editor.cue = i }
    onClosing: { EditorOps.path = prevPath; EditorOps.cue = prevCue; win.destroy() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 36; color: Theme.toolbar
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                spacing: 6
                Button { text: qsTr("New Prop"); font.pixelSize: Theme.small; implicitHeight: 24; onClicked: { const u = Props.add(); editor.cue = Props.indexOf(u) } }
                Text { text: qsTr("Name"); color: Theme.textDim; font.pixelSize: Theme.small }
                TextField { implicitWidth: 180; implicitHeight: 24; font.pixelSize: Theme.small; enabled: !!win.prop; text: win.prop ? win.prop.name : ""; onEditingFinished: Props.rename(win.prop.uuid, text) }
                CheckBox { id: ac; text: qsTr("Auto Clear"); font.pixelSize: Theme.small; enabled: !!win.prop; checked: win.prop ? win.prop.autoClear : false; onToggled: Props.setAutoClear(win.prop.uuid, checked, dur.value) }
                SpinBox { id: dur; implicitHeight: 24; implicitWidth: 90; font.pixelSize: Theme.small; from: 1; to: 3600; editable: true; enabled: ac.checked
                          value: win.prop && win.prop.autoClearDuration > 0 ? win.prop.autoClearDuration : 10
                          onValueModified: Props.setAutoClear(win.prop.uuid, ac.checked, value) }
                Text { text: qsTr("sec"); color: Theme.textDim; font.pixelSize: Theme.small }
                Item { Layout.fillWidth: true }
                Button { text: win.prop && win.prop.active ? qsTr("Hide") : qsTr("Show"); font.pixelSize: Theme.small; implicitHeight: 24; enabled: !!win.prop; onClicked: Props.toggle(win.prop.uuid) }
                Button { text: qsTr("Delete"); font.pixelSize: Theme.small; implicitHeight: 24; enabled: !!win.prop; onClicked: Props.remove(win.prop.uuid) }
            }
        }
        EditorView {
            id: editor
            Layout.fillWidth: true; Layout.fillHeight: true
            path: Props.renderPath
        }
    }
}
