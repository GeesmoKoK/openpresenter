import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Ambon

// Editable list of actions (SPEC §4.17) used by the macro and calendar editors.
// `actions` is a list of Actions.toMap() maps; every edit emits edited(newList).
Item {
    id: root
    property var actions: []
    property int current: -1
    readonly property var act: current >= 0 && current < actions.length ? actions[current] : null
    signal edited(var actions)

    function commit(list) { root.edited(list) }
    function set(key, value) {
        const list = actions.slice()
        const m = Object.assign({}, list[current]); m[key] = value; list[current] = m
        commit(list)
    }
    function setTarget(uuid, name) {
        const list = actions.slice()
        const m = Object.assign({}, list[current]); m.target = uuid; m.targetName = name; list[current] = m
        commit(list)
    }
    function add(type) { const list = actions.slice(); list.push(Actions.newAction(type)); current = list.length - 1; commit(list) }
    function removeAt(i) { const list = actions.slice(); list.splice(i, 1); current = Math.min(current, list.length - 1); commit(list) }
    function move(i, d) { const list = actions.slice(); const j = i + d; if (j < 0 || j >= list.length) return; const t = list[i]; list[i] = list[j]; list[j] = t; current = j; commit(list) }

    component Field: TextField {
        implicitHeight: 22; font.pixelSize: Theme.small; selectByMouse: true
        leftPadding: 4; rightPadding: 4; topPadding: 2; bottomPadding: 2; color: Theme.text
        background: Rectangle { radius: 3; color: Theme.control; border.color: parent.activeFocus ? Theme.select : "transparent" }
    }
    component Combo: ComboBox { implicitHeight: 22; font.pixelSize: Theme.small; Layout.fillWidth: true }
    component Lbl: Text { color: Theme.textDim; font.pixelSize: Theme.small; Layout.preferredWidth: 90 }
    // picker over a list of {uuid, name} objects
    component Picker: Combo {
        property var items: []
        property string nameKey: "name"
        model: items.map(x => x[nameKey])
        currentIndex: root.act ? items.findIndex(x => x.uuid === root.act.target || (!root.act.target && x[nameKey] === root.act.targetName)) : -1
        onActivated: (i) => root.setTarget(items[i].uuid, items[i][nameKey])
    }

    RowLayout {
        anchors.fill: parent
        spacing: 8
        // list
        ColumnLayout {
            Layout.preferredWidth: 260; Layout.fillHeight: true
            spacing: 2
            ListView {
                id: list
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                model: root.actions
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    width: list.width; height: 28
                    color: root.current === index ? Theme.highlight : index % 2 ? Theme.panel : Theme.panelAlt
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 2; anchors.rightMargin: 4
                        CheckBox { checked: modelData.enabled; onToggled: { root.current = index; root.set("enabled", checked) } }
                        Text { Layout.fillWidth: true; text: Actions.describe(modelData); color: modelData.enabled ? Theme.text : Theme.textDisabled; font.pixelSize: Theme.small; elide: Text.ElideRight }
                        Text { visible: modelData.delay > 0; text: modelData.delay + "s"; color: Theme.textDim; font.pixelSize: Theme.tiny }
                    }
                    MouseArea { anchors.fill: parent; anchors.leftMargin: 28; onClicked: root.current = index }
                }
                Text { anchors.centerIn: parent; visible: list.count === 0; text: qsTr("No actions"); color: Theme.textDisabled; font.pixelSize: Theme.small }
            }
            RowLayout {
                Button { text: qsTr("Add Action ▾"); font.pixelSize: Theme.small; implicitHeight: 24; onClicked: addMenu.popup()
                    Menu {
                        id: addMenu
                        Repeater { model: Actions.actionTypes(); MenuItem { text: modelData.category + " ▸ " + modelData.name; onTriggered: root.add(modelData.type) } }
                    }
                }
                ShowControlsButton { iconName: "minus"; enabled: root.act !== null; onClicked: root.removeAt(root.current); ToolTip.text: qsTr("Remove Action") }
                ShowControlsButton { iconName: "chevron"; rotation: 180; enabled: root.current > 0; onClicked: root.move(root.current, -1) }
                ShowControlsButton { iconName: "chevron"; enabled: root.act !== null && root.current < root.actions.length - 1; onClicked: root.move(root.current, 1) }
                ShowControlsButton { iconName: "play"; enabled: root.act !== null; onClicked: Actions.runMap(root.act); ToolTip.text: qsTr("Test Action") }
            }
        }
        // detail
        ScrollView {
            Layout.fillWidth: true; Layout.fillHeight: true
            visible: root.act !== null
            clip: true
            GridLayout {
                id: form
                width: parent.width
                columns: 2; columnSpacing: 6; rowSpacing: 4
                readonly property string t: root.act ? root.act.type : ""

                Lbl { text: qsTr("Name") }
                Field { Layout.fillWidth: true; text: root.act ? root.act.name : ""; onEditingFinished: root.set("name", text) }
                Lbl { text: qsTr("Delay (s)") }
                Field { Layout.preferredWidth: 70; text: root.act ? root.act.delay : "0"; onEditingFinished: root.set("delay", Number(text)) }

                // media / audio
                Lbl { visible: form.t === "media" || form.t === "audio"; text: qsTr("File") }
                RowLayout {
                    visible: form.t === "media" || form.t === "audio"
                    Layout.fillWidth: true
                    Field { Layout.fillWidth: true; text: root.act && root.act.file ? root.act.file : ""; onEditingFinished: root.set("file", text) }
                    Button { text: qsTr("Choose…"); font.pixelSize: Theme.small; implicitHeight: 22; onClicked: fileDialog.open() }
                }
                Lbl { visible: form.t === "media"; text: qsTr("Layer") }
                Combo { visible: form.t === "media"; model: [qsTr("Background"), qsTr("Foreground")]; currentIndex: root.act && root.act.foreground ? 1 : 0; onActivated: root.set("foreground", currentIndex === 1) }
                Lbl { visible: form.t === "audio"; text: qsTr("Type") }
                Combo { visible: form.t === "audio"; model: [qsTr("Tune"), qsTr("Sound Effect")]; currentIndex: root.act && root.act.sound ? 1 : 0; onActivated: root.set("sound", currentIndex === 1) }
                Lbl { visible: form.t === "media" || form.t === "audio"; text: qsTr("Playback") }
                Combo { visible: form.t === "media" || form.t === "audio"; model: [qsTr("Stop"), qsTr("Loop")]; currentIndex: root.act && root.act.loop ? 1 : 0; onActivated: root.set("loop", currentIndex === 1) }

                // timer
                Lbl { visible: form.t === "timer"; text: qsTr("Timer") }
                Picker { visible: form.t === "timer"; items: Timers.list }
                Lbl { visible: form.t === "timer"; text: qsTr("Action") }
                Combo { visible: form.t === "timer"; model: [qsTr("Start"), qsTr("Stop"), qsTr("Reset"), qsTr("Reset and Start"), qsTr("Stop and Reset"), qsTr("Increment")]
                        currentIndex: root.act ? root.act.op || 0 : 0; onActivated: root.set("op", currentIndex) }
                Lbl { visible: form.t === "timer" && root.act.op === 5; text: qsTr("Increment (s)") }
                Field { visible: form.t === "timer" && root.act.op === 5; Layout.preferredWidth: 70; text: root.act ? root.act.increment || 0 : 0; onEditingFinished: root.set("increment", Number(text)) }
                Lbl { visible: form.t === "timer"; text: qsTr("Set Configuration") }
                RowLayout {
                    visible: form.t === "timer"
                    CheckBox { checked: root.act ? !!root.act.setConfig : false; onToggled: root.set("setConfig", checked) }
                    Field { enabled: root.act ? !!root.act.setConfig : false; Layout.preferredWidth: 80; text: root.act && root.act.duration ? root.act.duration : "00:05:00"; onEditingFinished: root.set("duration", text) }
                }

                // clear
                Lbl { visible: form.t === "clear"; text: qsTr("Layer") }
                Combo { visible: form.t === "clear"; model: [qsTr("All"), qsTr("Audio"), qsTr("Media"), qsTr("Live Video"), qsTr("Props"), qsTr("Slide"), qsTr("Logo"), qsTr("Messages"), qsTr("Audio Effects")]
                        currentIndex: root.act ? root.act.layer || 0 : 0; onActivated: root.set("layer", currentIndex) }
                Lbl { visible: form.t === "clear" || form.t === "presentation"; text: qsTr("Destination") }
                Combo { visible: form.t === "clear" || form.t === "presentation"; model: [qsTr("Presentation"), qsTr("Announcements")]; currentIndex: root.act && root.act.announcements ? 1 : 0; onActivated: root.set("announcements", currentIndex === 1) }

                Lbl { visible: form.t === "clearGroup"; text: qsTr("Clear Group") }
                Picker { visible: form.t === "clearGroup"; items: ClearGroups.list }

                // prop
                Lbl { visible: form.t === "prop"; text: qsTr("Prop") }
                Picker { visible: form.t === "prop"; items: Props.allProps }
                Lbl { visible: form.t === "prop"; text: qsTr("Action") }
                Combo { visible: form.t === "prop"; model: [qsTr("Trigger"), qsTr("Clear")]; currentIndex: root.act && root.act.clear ? 1 : 0; onActivated: root.set("clear", currentIndex === 1) }
                Lbl { visible: form.t === "prop" && !root.act.clear; text: qsTr("Auto Clear") }
                RowLayout {
                    visible: form.t === "prop" && !root.act.clear
                    CheckBox { checked: root.act ? !!root.act.autoClear : false; onToggled: root.set("autoClear", checked) }
                    Field { Layout.preferredWidth: 60; text: root.act ? root.act.autoClearSeconds || 0 : 0; onEditingFinished: root.set("autoClearSeconds", Number(text)) }
                    CheckBox { text: qsTr("Follows prop duration"); font.pixelSize: Theme.tiny; checked: root.act ? !!root.act.followsDuration : false; onToggled: root.set("followsDuration", checked) }
                }

                Lbl { visible: form.t === "message"; text: qsTr("Message") }
                Picker { visible: form.t === "message"; items: Messages.list; nameKey: "title" }
                Lbl { visible: form.t === "macro"; text: qsTr("Macro") }
                Picker { visible: form.t === "macro"; items: Macros.allMacros }
                Lbl { visible: form.t === "presentation"; text: qsTr("Presentation") }
                Picker { visible: form.t === "presentation"; items: App.documents.map(d => ({ uuid: "", name: d.name })) }

                // playlists
                Lbl { visible: form.t === "audioBinPlaylist" || form.t === "libraryPlaylist" || form.t === "mediaBinPlaylist"; text: qsTr("Playlist") }
                Combo {
                    visible: form.t === "audioBinPlaylist" || form.t === "libraryPlaylist" || form.t === "mediaBinPlaylist"
                    readonly property var items: (form.t === "audioBinPlaylist" ? AudioPlaylists.playlists : form.t === "libraryPlaylist" ? App.playlists : []).filter(p => !p.folder)
                    model: items.length ? items.map(p => p.name) : [root.act && root.act.playlistName ? root.act.playlistName : ""]
                    editable: form.t === "mediaBinPlaylist"
                    currentIndex: root.act ? Math.max(0, items.findIndex(p => p.uuid === root.act.playlist)) : -1
                    onActivated: (i) => { const list = root.actions.slice(); const m = Object.assign({}, list[root.current]); m.playlist = items[i].uuid; m.playlistName = items[i].name; list[root.current] = m; root.commit(list) }
                    onAccepted: root.set("playlistName", editText)
                }

                // transport
                Lbl { visible: form.t === "transport"; text: qsTr("Command") }
                Combo { visible: form.t === "transport"; model: ["play", "pause", "jump"]; currentIndex: root.act ? Math.max(0, model.indexOf(root.act.command)) : 0; onActivated: root.set("command", model[currentIndex]) }
                Lbl { visible: form.t === "transport" && root.act.command === "jump"; text: qsTr("Time (s)") }
                Field { visible: form.t === "transport" && root.act.command === "jump"; Layout.preferredWidth: 70; text: root.act ? root.act.time || 0 : 0; onEditingFinished: root.set("time", Number(text)) }

                Lbl { visible: form.t === "capture"; text: qsTr("Capture") }
                Combo { visible: form.t === "capture"; model: [qsTr("Start"), qsTr("Stop")]; currentIndex: root.act && root.act.start ? 0 : 1; onActivated: root.set("start", currentIndex === 0) }

                Lbl { visible: form.t === "slideDestination" || form.t === "stageLayout"; text: qsTr("Slide Target") }
                Combo { visible: form.t === "slideDestination" || form.t === "stageLayout"; model: [qsTr("No Change"), qsTr("Stage Only"), qsTr("Stage + Audience")]
                        currentIndex: root.act ? root.act.slideTarget || 0 : 0; onActivated: root.set("slideTarget", currentIndex) }

                // targets owned by other modules: identified by name
                Lbl { visible: ["look", "mask", "communication"].indexOf(form.t) >= 0; text: form.t === "look" ? qsTr("Look") : form.t === "mask" ? qsTr("Mask") : qsTr("Device") }
                Field { visible: ["look", "mask", "communication"].indexOf(form.t) >= 0; Layout.fillWidth: true; text: root.act && root.act.targetName ? root.act.targetName : ""; onEditingFinished: root.setTarget("", text) }
                Lbl { visible: form.t === "communication"; text: qsTr("MIDI ch / note / vel") }
                RowLayout {
                    visible: form.t === "communication"
                    Field { Layout.preferredWidth: 40; text: root.act ? root.act.channel || 0 : 0; onEditingFinished: root.set("channel", Number(text)) }
                    Field { Layout.preferredWidth: 40; text: root.act ? root.act.note || 0 : 0; onEditingFinished: root.set("note", Number(text)) }
                    Field { Layout.preferredWidth: 40; text: root.act ? root.act.velocity || 0 : 0; onEditingFinished: root.set("velocity", Number(text)) }
                    CheckBox { text: qsTr("Note On"); font.pixelSize: Theme.tiny; checked: root.act ? !!root.act.noteOn : true; onToggled: root.set("noteOn", checked) }
                }
                Lbl { visible: form.t === "audioInput"; text: qsTr("Input") }
                Field { visible: form.t === "audioInput"; Layout.preferredWidth: 50; text: root.act ? root.act.index || 0 : 0; onEditingFinished: root.set("index", Number(text)) }
            }
        }
    }

    FileDialog {
        id: fileDialog
        title: qsTr("Choose Media")
        onAccepted: root.set("file", App.toLocalFile(selectedFile.toString()))
    }
}
