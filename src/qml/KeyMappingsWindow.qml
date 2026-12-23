import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Edit > Key Mappings… (SPEC §4.22): Command | Shortcut. Double-click a row, press the keys, Enter saves.
ShowControlsWindow {
    id: win
    property var menu                      // MainMenu, for the menu commands and their defaults
    property string editing: ""            // row key being recorded
    property string recorded
    property string filter: ""
    property bool customizedOnly: false
    property bool conflictsOnly: false
    width: 620; height: 620
    title: qsTr("Key Mappings")

    readonly property var rows: {
        if (KeyMap.revision < 0 || Screens.revision < 0 || StageLayouts.revision < 0 || !visible) return []
        const out = menu.commands.map(c => ({ kind: "menu", id: c.id, name: c.id.replace(/\//g, " ▸ "), def: c.def, mode: c.mode }))
            .concat(KeyMap.targets().map(t => ({ kind: t.kind, id: t.id, name: t.name, def: "", missing: t.missing === true })))
        const used = {}
        for (const r of out) {
            const own = KeyMap.sequence(r.kind, r.id)
            r.custom = own !== undefined
            r.seq = r.custom ? own : r.def
            if (r.seq) (used[r.seq] = used[r.seq] || []).push(r)
        }
        for (const r of out) r.conflict = !!r.seq && used[r.seq].some(o => o !== r && !(o.mode && r.mode && o.mode !== r.mode))
        return out
    }
    readonly property var shown: rows.filter(r => (!customizedOnly || r.custom) && (!conflictsOnly || r.conflict)
                                             && (!filter || (r.name + " " + r.seq).toLowerCase().includes(filter.toLowerCase())))
    function save() {
        const r = rows.find(x => x.kind + x.id === editing)
        editing = ""
        if (!r) return
        if (recorded === r.def) KeyMap.reset(r.kind, r.id)
        else KeyMap.assign(r.kind, r.id, r.name.split(" ▸ ").slice(1).join(" ▸ "), recorded)
    }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10; spacing: 8
        RowLayout {
            ShowControlsField { objectName: "keyFilter"; Layout.fillWidth: true; placeholderText: qsTr("Filter"); onTextChanged: win.filter = text }
            Button { implicitHeight: 24; checkable: true; text: qsTr("Customized"); onToggled: win.customizedOnly = checked }
            Button { implicitHeight: 24; checkable: true; text: qsTr("Conflicts"); onToggled: win.conflictsOnly = checked }
        }
        ListView {
            id: list
            objectName: "keyList"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            model: win.shown
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool recording: win.editing === modelData.kind + modelData.id
                width: list.width; height: 26
                color: recording ? Theme.highlight : index % 2 ? Theme.panel : Theme.panelAlt
                Text { x: 8; width: parent.width * 0.62; anchors.verticalCenter: parent.verticalCenter; textFormat: Text.PlainText; text: row.modelData.missing ? qsTr("%1 (missing)").arg(row.modelData.name) : row.modelData.name; color: row.modelData.missing ? Theme.warn : Theme.text; elide: Text.ElideRight; font.pixelSize: Theme.body }
                Text {
                    x: parent.width * 0.65; width: parent.width * 0.35 - 30; anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText; text: row.recording ? (win.recorded || qsTr("Press keys…")) : row.modelData.seq
                    color: row.recording ? Theme.select : row.modelData.conflict ? Theme.warn : row.modelData.custom ? Theme.live : Theme.textDim; font.pixelSize: Theme.body
                }
                MouseArea { anchors.fill: parent; onDoubleClicked: { win.recorded = row.modelData.seq; win.editing = row.modelData.kind + row.modelData.id; recorder.forceActiveFocus() } }
                ToolButton { anchors.right: parent.right; anchors.rightMargin: 12; height: parent.height; text: "↺"; visible: row.modelData.custom; onClicked: KeyMap.reset(row.modelData.kind, row.modelData.id)
                             ToolTip.visible: hovered; ToolTip.text: qsTr("Default: %1").arg(row.modelData.def || qsTr("none")) }
            }
        }
        Item {
            id: recorder
            objectName: "keyRecorder"
            onActiveFocusChanged: if (!activeFocus) win.editing = ""
            Keys.onShortcutOverride: (e) => e.accepted = win.editing !== ""
            Keys.onPressed: (e) => {
                if (!win.editing) return
                e.accepted = true
                if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) win.save()
                else if (e.key === Qt.Key_Escape) win.editing = ""
                else if (e.key === Qt.Key_Backspace && !e.modifiers) win.recorded = ""
                else win.recorded = KeyMap.sequenceOf(e.key, e.modifiers) || win.recorded
            }
        }
        RowLayout {
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textDim; font.pixelSize: Theme.small
                   text: win.editing ? qsTr("Press the keys, then Enter to save. Backspace: no shortcut. Esc: cancel.")
                                     : qsTr("Double-click a command to change it. Orange: customized. Yellow: used twice. Keys without Ctrl or Alt work in Show mode only.") }
            Button { implicitHeight: 24; text: qsTr("Restore Defaults"); onClicked: KeyMap.resetAll() }
        }
    }
}
