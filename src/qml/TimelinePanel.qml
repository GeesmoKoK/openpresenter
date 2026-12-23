import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// Presentation timeline (SPEC §3.1.5): transport row + tracks (Slides, Media, Audio, Actions) with draggable cues.
Rectangle {
    id: root
    objectName: "timelinePanel"
    property string path
    property var slides                    // SlidesModel of the slide view
    color: Theme.panel
    readonly property var st: { if (!visible || Timeline.tick < 0 || DocStore.revision(path) < 0) return ({}); return Timeline.state(path) }
    property int rev: 0
    Connections { target: DocStore; function onDocumentChanged(p) { if (p === root.path) root.rev++ } }
    readonly property var cues: { if (!visible || rev < 0) return []; return Timeline.cues(path) }
    readonly property real duration: Math.max(1, st.duration || 60)
    property real zoom: 1                  // 1 = the whole timeline fits
    readonly property real pps: (view.width - 20) * zoom / duration
    readonly property var tracks: [qsTr("Slides"), qsTr("Media"), qsTr("Audio"), qsTr("Actions")]
    readonly property var tints: [Theme.live, Theme.media, Theme.on, Theme.canvas]

    // with timecode on: offset + position as HH:MM:SS:FF (30 frames), as the reference timecode reads
    function clock(s) {
        const p2 = (n) => ("0" + Math.floor(n)).slice(-2)
        if (st.timecode) { s += st.offset; return p2(s / 3600) + ":" + p2(s / 60 % 60) + ":" + p2(s % 60) + ":" + p2(s % 1 * 30) }
        return Math.floor(s / 60) + ":" + p2(s % 60) + "." + Math.floor(s % 1 * 10)
    }
    function seconds(text) { return text.trim().split(":").reduce((a, p) => a * 60 + (parseFloat(p) || 0), 0) }
    // edits go through the undo stack of the document
    function edit(f) { EditorOps.beginSlideOp(path); try { f() } finally { EditorOps.endSlideOp() } }

    function setAudio(file) { edit(() => Timeline.set(path, "audio", file)) }
    function dropAudio(d) {   // the timeline has one track: the first audio file
        const f = d.hasUrls ? d.urls.map(String).find(u => u.startsWith("file:") && App.isAudioFile(u)) : undefined
        if (f) setAudio(f); else d.accepted = false
    }
    DropArea { anchors.fill: parent; keys: ["text/uri-list"]; onDropped: (d) => root.dropAudio(d) }   // beside the tracks

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 34; color: Theme.toolbar
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 8
                spacing: 4
                AbstractButton {
                    objectName: "timelineRecord"
                    implicitWidth: 26; implicitHeight: 24
                    onClicked: Timeline.setRecording(root.path, !root.st.recording)
                    ToolTip.visible: hovered; ToolTip.text: root.st.recording ? qsTr("Recording: what you trigger while playing is added here") : qsTr("Record")
                    contentItem: Item { Rectangle { anchors.centerIn: parent; width: 13; height: 13; radius: 7; color: root.st.recording ? Theme.clearAll : "transparent"; border.width: 2; border.color: Theme.clearAll } }
                }
                ToolButtonPP { iconName: "begin"; showLabel: false; implicitWidth: 26; implicitHeight: 24; ToolTip.text: qsTr("Go to Beginning"); onClicked: Timeline.seek(root.path, 0) }
                ToolButtonPP { objectName: "timelinePlay"; iconName: root.st.playing ? "pause" : "play"; showLabel: false; implicitWidth: 26; implicitHeight: 24; tint: root.st.playing ? Theme.live : Theme.text; onClicked: Timeline.toggle(root.path) }
                Text { text: root.clock(root.st.position || 0); color: Theme.text; font.family: Theme.font; font.features: Theme.digits; font.pixelSize: Theme.body; Layout.preferredWidth: 86 }
                Text { text: qsTr("Duration"); color: Theme.textDim; font.pixelSize: Theme.small }
                ShowControlsField {
                    objectName: "timelineDuration"
                    Layout.preferredWidth: 60
                    text: Math.floor(root.duration / 60) + ":" + ("0" + Math.floor(root.duration % 60)).slice(-2)
                    onEditingFinished: { const s = root.seconds(text); if (s > 0 && Math.abs(s - Math.floor(root.duration)) >= 1) Timeline.set(root.path, "duration", s) }
                }
                CheckBox { text: qsTr("Loop"); font.pixelSize: Theme.small; checked: root.st.loop === true; onToggled: Timeline.set(root.path, "loop", checked) }
                CheckBox { text: qsTr("Timecode"); font.pixelSize: Theme.small; checked: root.st.timecode === true; onToggled: Timeline.set(root.path, "timecode", checked)
                           ToolTip.visible: hovered; ToolTip.text: qsTr("Shows the position as timecode from the offset. Following an incoming timecode signal is not available.") }
                ShowControlsField { visible: root.st.timecode === true; Layout.preferredWidth: 74; text: { const o = root.st.offset || 0; const p = (n) => ("0" + Math.floor(n)).slice(-2); return p(o / 3600) + ":" + p(o / 60 % 60) + ":" + p(o % 60) }
                                    onEditingFinished: Timeline.set(root.path, "offset", root.seconds(text)) }
                Button { objectName: "timelineAudioButton"; implicitHeight: 22; font.pixelSize: Theme.small; text: root.st.audio ? "♪ " + Theme.plain(root.st.audio).replace(/&/g, "&&") : qsTr("Audio…"); onClicked: root.st.audio ? audioMenu.popup() : audioDialog.open()
                         ToolTip.visible: hovered; ToolTip.text: root.st.audio ? qsTr("Replace or remove the audio track") : qsTr("Audio that plays with the timeline") }
                Item { Layout.fillWidth: true }
                Slider { implicitWidth: 90; from: 1; to: 20; value: root.zoom; onMoved: root.zoom = value; ToolTip.visible: hovered; ToolTip.text: qsTr("Zoom") }
            }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 0
            Column {
                Layout.preferredWidth: 60; Layout.fillHeight: true
                Item { width: 60; height: 18 }
                Repeater { model: root.tracks; Rectangle { width: 60; height: (view.height - 18) / 4; color: Theme.toolbar; border.color: Theme.separator
                           Text { anchors.centerIn: parent; textFormat: Text.PlainText; text: modelData; color: Theme.textDim; font.pixelSize: Theme.tiny } } }
            }
            Flickable {
                id: view
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                contentWidth: root.duration * root.pps + 20
                boundsBehavior: Flickable.StopAtBounds
                interactive: root.zoom > 1
                ScrollBar.horizontal: ScrollBar {}
                readonly property real rowH: (height - 18) / 4

                Item {
                    id: area
                    width: view.contentWidth; height: view.height
                    // ruler: a label every 1, 5, 10, 30, 60... seconds so that labels do not touch
                    readonly property real step: [1, 5, 10, 30, 60, 300, 600, 1800, 3600].find(s => s * root.pps > 50) || 7200
                    Repeater {
                        model: Math.min(2000, Math.floor(root.duration / area.step) + 1)
                        Item { x: index * area.step * root.pps
                               Rectangle { width: 1; height: view.height; color: Theme.separator }
                               Text { x: 3; y: 2; text: Math.floor(index * area.step / 60) + ":" + ("0" + index * area.step % 60).slice(-2); color: Theme.textDim; font.pixelSize: Theme.tiny } }
                    }
                    Repeater { model: 4; Rectangle { y: 18 + index * view.rowH; width: area.width; height: 1; color: Theme.separator } }
                    MouseArea {   // ruler and empty tracks: move the playhead; right click: insert there
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onPressed: (e) => { if (e.button === Qt.LeftButton) Timeline.seek(root.path, e.x / root.pps); else { insertMenu.time = Math.min(root.duration, e.x / root.pps); insertMenu.popup() } }
                        onPositionChanged: (e) => { if (pressedButtons & Qt.LeftButton) Timeline.seek(root.path, e.x / root.pps) }
                    }
                    DropArea {
                        anchors.fill: parent
                        onDropped: (d) => {
                            if (d.formats.indexOf("application/x-openpresenter-media") >= 0) {
                                const at = d.x / root.pps   // of the ruler as it is now: a cue may make it longer
                                root.edit(() => d.getDataAsString("application/x-openpresenter-media").split(",").forEach((i, n) => Timeline.addMedia(root.path, Number(i), at + n)))   // several: a second apart
                            }
                            else root.dropAudio(d)
                        }
                        Rectangle { visible: parent.containsDrag; x: parent.drag.x; width: 2; height: parent.height; color: Theme.media }
                    }
                    Rectangle {   // the timeline's own audio, under the audio cues
                        objectName: "timelineAudio"
                        visible: !!root.st.audio
                        y: 18 + 2 * view.rowH + 3; width: root.duration * root.pps; height: view.rowH - 6
 color: Qt.alpha(Theme.on, 0.25); border.color: Theme.on
                        Text { x: Math.min(view.contentX, parent.width / 2) + 6; width: Math.max(0, parent.width - x - 6); anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; textFormat: Text.PlainText; text: root.st.audio || ""; color: Theme.text; font.pixelSize: Theme.tiny }
                        MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: audioMenu.popup() }
                    }
                    Repeater {
                        model: root.cues
                        Rectangle {
                            id: chip
                            required property var modelData
                            x: modelData.time * root.pps; y: 18 + modelData.track * view.rowH + 3
                            width: Math.max(16, Math.min(120, chipText.implicitWidth + 12)); height: view.rowH - 6
                            color: modelData.track === 0 ? modelData.color : Theme.control
                            border.color: root.tints[modelData.track]; border.width: 1
                            Rectangle { width: 2; height: parent.height; color: root.tints[chip.modelData.track] }
                            Text { id: chipText; x: 6; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, 108); elide: Text.ElideRight; text: chip.modelData.name; textFormat: Text.PlainText; color: "white"; font.pixelSize: Theme.tiny }
                            MouseArea {
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                drag.target: chip; drag.axis: Drag.XAxis; drag.minimumX: 0; drag.maximumX: root.duration * root.pps
                                property bool dragged: false
                                drag.onActiveChanged: if (drag.active) dragged = true
                                onReleased: if (dragged) { dragged = false; const t = chip.x / root.pps, i = chip.modelData.index; root.edit(() => Timeline.move(root.path, i, t)) }
                                onClicked: (e) => { if (e.button === Qt.RightButton) { cueMenu.cue = chip.modelData; cueMenu.popup() } }
                                hoverEnabled: true
                                ToolTip.visible: containsMouse && !pressed; ToolTip.text: root.clock(chip.modelData.time) + "  " + chip.modelData.name
                            }
                        }
                    }
                    Rectangle {   // playhead
                        x: (root.st.position || 0) * root.pps - 1; width: 2; height: parent.height; color: root.st.recording ? Theme.clearAll : Theme.live
                        Rectangle { x: -4; width: 10; height: 8; color: parent.color }
                    }
                    Rectangle {   // drag the end to change the duration
                        x: root.duration * root.pps; width: 6; height: parent.height; color: Theme.controlPressed
                        MouseArea { anchors.fill: parent; cursorShape: Qt.SizeHorCursor; drag.target: parent; drag.axis: Drag.XAxis; drag.minimumX: 10
                                    onReleased: { const d = parent.x / root.pps; parent.x = Qt.binding(() => root.duration * root.pps); Timeline.set(root.path, "duration", d) } }
                    }
                }
            }
        }
    }

    Menu {
        id: insertMenu
        property real time: 0
        Menu {
            title: qsTr("Insert Slide")
            Repeater { model: root.slides; MenuItem { text: model.number + "  " + (model.text || model.group || "").split("\n")[0].slice(0, 40); onTriggered: root.edit(() => Timeline.addSlide(root.path, model.cue, insertMenu.time)) } }
        }
        Menu {
            title: qsTr("Insert Media")
            Repeater { model: MediaPlaylists.items; MenuItem { text: modelData.name; onTriggered: root.edit(() => Timeline.addMedia(root.path, modelData.index, insertMenu.time)) } }
        }
        Menu {
            title: qsTr("Insert Macro")
            Repeater { model: Macros.allMacros; MenuItem { text: modelData.name; onTriggered: root.edit(() => Timeline.addAction(root.path, { type: "macro", enabled: true, target: modelData.uuid, targetName: modelData.name }, insertMenu.time)) } }
        }
        Menu {
            title: qsTr("Insert Clear")
            Repeater { model: [[0, qsTr("All")], [5, qsTr("Slide")], [2, qsTr("Media")], [1, qsTr("Audio")], [4, qsTr("Props")], [7, qsTr("Messages")]]
                       MenuItem { text: modelData[1]; onTriggered: root.edit(() => Timeline.addAction(root.path, { type: "clear", enabled: true, layer: modelData[0] }, insertMenu.time)) } }
        }
        MenuItem { text: qsTr("Audio…"); onTriggered: audioDialog.open() }
        MenuSeparator {}
        MenuItem { text: qsTr("Delete All Cues"); enabled: root.cues.length > 0; onTriggered: root.edit(() => Timeline.clear(root.path)) }
    }
    Menu {
        id: audioMenu
        objectName: "timelineAudioMenu"
        MenuItem { text: qsTr("Replace…"); onTriggered: audioDialog.open() }
        MenuItem { text: qsTr("Remove"); onTriggered: root.setAudio("") }
    }
    Menu {
        id: cueMenu
        property var cue: ({})
        MenuItem { text: qsTr("Move to Playhead"); onTriggered: root.edit(() => Timeline.move(root.path, cueMenu.cue.index, root.st.position)) }
        MenuItem { text: qsTr("Delete"); onTriggered: root.edit(() => Timeline.remove(root.path, cueMenu.cue.index)) }
    }
    FileDialog { id: audioDialog; title: qsTr("Audio for the Timeline"); nameFilters: [qsTr("Audio (*.mp3 *.wav *.m4a *.aac *.flac *.ogg *.aif *.aiff)")]; onAccepted: root.setAudio(String(selectedFile)) }
}
