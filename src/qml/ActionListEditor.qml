import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// Editable list of actions (SPEC §4.17) used by the macro and calendar editors.
// `actions` is a list of Actions.toMap() maps; every edit emits edited(newList).
Item {
    id: root
    property var actions: []
    property int current: 0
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

    // by uuid, else by name, as the actions are run
    function find(items, uuid, name, nameKey, none) {
        const i = uuid ? items.findIndex(x => x.uuid === uuid) : -1
        return i >= 0 ? i : name ? items.findIndex(x => x[nameKey || "name"] === name) : uuid || none === undefined ? -1 : none
    }
    function merge(values) { const list = actions.slice(); list[current] = Object.assign({}, list[current], values); commit(list) }

    component Combo: ShowControlsCombo { implicitHeight: 22; font.pixelSize: Theme.small; Layout.fillWidth: true }
    component Lbl: Text { textFormat: Text.PlainText; color: Theme.textDim; font.pixelSize: Theme.small; Layout.preferredWidth: 90 }
    // picker over a list of {uuid, name} objects
    component Picker: Combo {
        property var items: []
        property string nameKey: "name"
        model: items.map(x => x[nameKey])
        property int none: -1     // the item for an action without a target
        currentIndex: root.act ? root.find(items, root.act.target, root.act.targetName, nameKey, none) : -1
        displayText: currentIndex < 0 && root.act ? root.act.targetName || "" : currentText   // not in the list: its name in the file
        onActivated: (i) => root.setTarget(items[i].uuid, items[i][nameKey])
    }

    RowLayout {
        anchors.fill: parent
        spacing: 8
        // list
        ColumnLayout {
            Layout.preferredWidth: 260; Layout.fillWidth: false; Layout.fillHeight: true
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
                        ShowControlsCheck { checked: modelData.enabled; onToggled: { root.current = index; root.set("enabled", checked) } }
                        Text { Layout.fillWidth: true; text: Actions.describe(modelData); textFormat: Text.PlainText; color: modelData.enabled ? Theme.text : Theme.textDisabled; font.pixelSize: Theme.small; elide: Text.ElideRight }
                        Text { visible: modelData.delay > 0; text: modelData.delay + "s"; color: Theme.textDim; font.pixelSize: Theme.tiny }
                    }
                    MouseArea { anchors.fill: parent; anchors.leftMargin: 28; onClicked: root.current = index }
                }
                DropArea {   // from the Action Palette
                    anchors.fill: parent
                    onDropped: (d) => { const t = d.getDataAsString("application/x-openpresenter-action"); if (t) root.add(t); else d.accepted = false }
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
            id: detail
            Layout.fillWidth: true; Layout.fillHeight: true
            visible: root.act !== null
            clip: true
            GridLayout {
                id: form
                width: detail.availableWidth
                columns: 2; columnSpacing: 6; rowSpacing: 4
                readonly property string t: root.act ? root.act.type : ""

                Lbl { text: qsTr("Name") }
                ShowControlsField { Layout.fillWidth: true; text: root.act ? root.act.name : ""; onEditingFinished: root.set("name", text) }
                Lbl { text: qsTr("Delay (s)") }
                ShowControlsField { Layout.preferredWidth: 70; text: root.act ? root.act.delay : "0"; onEditingFinished: root.set("delay", Number(text)) }

                // media / audio
                Lbl { visible: form.t === "media" || form.t === "audio"; text: qsTr("File") }
                RowLayout {
                    visible: form.t === "media" || form.t === "audio"
                    Layout.fillWidth: true
                    ShowControlsField { Layout.fillWidth: true; text: root.act && root.act.file ? root.act.file : ""; onEditingFinished: root.set("file", text) }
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
                ShowControlsField { visible: form.t === "timer" && root.act.op === 5; Layout.preferredWidth: 70; text: root.act ? root.act.increment || 0 : 0; onEditingFinished: root.set("increment", Number(text)) }
                Lbl { visible: form.t === "timer"; text: qsTr("Set Configuration") }
                RowLayout {
                    visible: form.t === "timer"
                    ShowControlsCheck { checked: root.act ? !!root.act.setConfig : false; onToggled: root.set("setConfig", checked) }
                    ShowControlsField { enabled: root.act ? !!root.act.setConfig : false; Layout.preferredWidth: 80; text: root.act && root.act.duration ? root.act.duration : "00:05:00"; onEditingFinished: root.set("duration", text) }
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
                    ShowControlsCheck { checked: root.act ? !!root.act.autoClear : false; onToggled: root.set("autoClear", checked) }
                    ShowControlsField { Layout.preferredWidth: 60; text: root.act ? root.act.autoClearSeconds || 0 : 0; onEditingFinished: root.set("autoClearSeconds", Number(text)) }
                    ShowControlsCheck { text: qsTr("Follows prop duration"); font.pixelSize: Theme.tiny; checked: root.act ? !!root.act.followsDuration : false; onToggled: root.set("followsDuration", checked) }
                }

                Lbl { visible: form.t === "message"; text: qsTr("Message") }
                Picker { visible: form.t === "message"; items: Messages.list; nameKey: "title" }
                Lbl { visible: form.t === "macro"; text: qsTr("Macro") }
                Picker { visible: form.t === "macro"; items: Macros.allMacros }
                Lbl { visible: form.t === "presentation"; text: qsTr("Presentation") }
                Picker { objectName: "actionPresentation"; visible: form.t === "presentation"; items: App.documents.map(d => ({ uuid: "", name: d.name })) }

                // playlists
                Lbl { visible: form.t === "audioBinPlaylist" || form.t === "libraryPlaylist" || form.t === "mediaBinPlaylist"; text: qsTr("Playlist") }
                Combo {
                    id: playlistBox
                    objectName: "actionPlaylist"
                    visible: form.t === "audioBinPlaylist" || form.t === "libraryPlaylist" || form.t === "mediaBinPlaylist"
                    readonly property var items: (form.t === "audioBinPlaylist" ? AudioPlaylists.playlists : form.t === "libraryPlaylist" ? App.playlists : MediaPlaylists.playlists).filter(p => !p.folder)
                    model: items.map(p => p.name)
                    currentIndex: root.act ? root.find(items, root.act.playlist, root.act.playlistName) : -1
                    displayText: currentIndex < 0 && root.act ? root.act.playlistName || "" : currentText
                    onActivated: (i) => root.merge({ playlist: items[i].uuid, playlistName: items[i].name, item: "", itemName: "" })
                }
                Lbl { visible: form.t === "libraryPlaylist"; text: qsTr("Item") }
                Combo {
                    objectName: "actionItem"
                    visible: form.t === "libraryPlaylist"
                    readonly property var items: visible && playlistBox.currentIndex >= 0 ? App.itemsOf(playlistBox.items[playlistBox.currentIndex].uuid).filter(i => i.kind === "presentation" || i.kind === "cue") : []
                    model: [qsTr("First Item")].concat(items.map(i => i.name))
                    currentIndex: !root.act || !(root.act.item || root.act.itemName) ? 0 : root.find(items, root.act.item, root.act.itemName) + 1 || -1
                    displayText: currentIndex < 0 && root.act ? root.act.itemName || qsTr("Missing item") : currentText
                    onActivated: (i) => root.merge({ item: i > 0 ? items[i - 1].uuid : "", itemName: i > 0 ? items[i - 1].name : "" })
                }

                Lbl { visible: form.t === "videoInput"; text: qsTr("Input") }
                Combo {
                    visible: form.t === "videoInput"
                    model: LiveVideo.inputs.map(i => i.name)
                    currentIndex: root.act ? LiveVideo.inputs.findIndex(i => i.device === root.act.inputDevice) : -1
                    onActivated: (i) => { const list = root.actions.slice(); const n = LiveVideo.inputs[i]; list[root.current] = Object.assign({}, list[root.current], { inputDevice: n.device, inputName: n.name, inputIndex: i }); root.commit(list) }
                }

                // transport
                Lbl { visible: form.t === "transport"; text: qsTr("Command") }
                Combo { visible: form.t === "transport"; model: ["play", "pause", "jump"]; currentIndex: root.act ? Math.max(0, model.indexOf(root.act.command)) : 0; onActivated: root.set("command", model[currentIndex]) }
                Lbl { visible: form.t === "transport" && root.act.command === "jump"; text: qsTr("Time (s)") }
                ShowControlsField { visible: form.t === "transport" && root.act.command === "jump"; Layout.preferredWidth: 70; text: root.act ? root.act.time || 0 : 0; onEditingFinished: root.set("time", Number(text)) }


                Lbl { visible: form.t === "capture"; text: qsTr("Capture") }
                Combo { visible: form.t === "capture"; model: [qsTr("Start"), qsTr("Stop")]; currentIndex: root.act && root.act.start ? 0 : 1; onActivated: root.set("start", currentIndex === 0) }

                Lbl { visible: form.t === "slideDestination" || form.t === "stageLayout"; text: qsTr("Slide Target") }
                Combo { visible: form.t === "slideDestination" || form.t === "stageLayout"; model: [qsTr("No Change"), qsTr("Stage Only"), qsTr("Stage + Audience")]
                        currentIndex: root.act ? root.act.slideTarget || 0 : 0; onActivated: root.set("slideTarget", currentIndex) }

                // targets owned by other modules: identified by name
                Lbl { visible: ["look", "mask", "communication"].indexOf(form.t) >= 0; text: form.t === "look" ? qsTr("Look") : form.t === "mask" ? qsTr("Mask") : qsTr("Device") }
                Picker { objectName: "actionLookMask"; visible: form.t === "look" || form.t === "mask"; none: form.t === "mask" ? 0 : -1; items: form.t === "look" ? Screens.looks : [{ uuid: "", name: qsTr("None") }].concat(Screens.masks) }
                Picker { visible: form.t === "communication" && items.length > 0; items: form.t === "communication" ? Actions.midiDevices() : []; Layout.columnSpan: 1 }
                Lbl { visible: form.t === "communication" && Actions.midiDevices().length === 0; text: Qt.platform.os === "linux" ? qsTr("No MIDI output port found") : qsTr("MIDI output works on Linux only"); Layout.fillWidth: true; wrapMode: Text.Wrap }
                // one stage layout per stage screen
                Repeater {
                    model: form.t === "stageLayout" ? Screens.screens.filter(s => s.type === "stage") : []
                    RowLayout {
                        Layout.columnSpan: 2
                        Lbl { text: modelData.name; elide: Text.ElideRight }
                        Combo {
                            readonly property var given: ((root.act || {}).assignments || []).find(a => a.screen.target === modelData.uuid || a.screen.targetName === modelData.name)
                            model: [qsTr("No Change")].concat(StageLayouts.layouts.map(l => l.name))
                            currentIndex: given ? StageLayouts.layouts.findIndex(l => l.uuid === given.layout.target || l.name === given.layout.targetName) + 1 : 0
                            onActivated: (i) => {
                                const l = (root.act.assignments || []).filter(a => a !== given)
                                if (i > 0) l.push({ screen: { target: modelData.uuid, targetName: modelData.name }, layout: { target: StageLayouts.layouts[i - 1].uuid, targetName: StageLayouts.layouts[i - 1].name } })
                                root.set("assignments", l)
                            }
                        }
                    }
                }
                Lbl { visible: form.t === "communication"; text: qsTr("MIDI ch / note / vel") }
                RowLayout {
                    visible: form.t === "communication"
                    ShowControlsField { Layout.preferredWidth: 40; text: root.act ? root.act.channel || 0 : 0; onEditingFinished: root.set("channel", Number(text)) }
                    ShowControlsField { Layout.preferredWidth: 40; text: root.act ? root.act.note || 0 : 0; onEditingFinished: root.set("note", Number(text)) }
                    ShowControlsField { Layout.preferredWidth: 40; text: root.act ? root.act.velocity || 0 : 0; onEditingFinished: root.set("velocity", Number(text)) }
                    ShowControlsCheck { text: qsTr("Note On"); font.pixelSize: Theme.tiny; checked: root.act ? !!root.act.noteOn : true; onToggled: root.set("noteOn", checked) }
                }
            }
        }
    }

    FileDialog {
        id: fileDialog
        title: qsTr("Choose Media")
        onAccepted: root.set("file", App.toLocalFile(selectedFile.toString()))
    }
}
