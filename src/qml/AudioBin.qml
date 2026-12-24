import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// Show Controls ▸ Audio (SPEC §4.13): audio playlists (collapsible, left), tracks (right),
// playback behaviour, Tune / Sound Effect per track. Click a track to play it.
Item {
    id: root
    property bool outlineOpen: width > 300
    function addItem() {
        const name = qsTr("Audio Playlist %1").arg(AudioPlaylists.playlists.length + 1)
        renameDialog.target = AudioPlaylists.createPlaylist(name)
        renameField.text = name
        renameDialog.open()
    }
    function fmt(ms) { const s = Math.max(0, Math.floor(ms / 1000)); return Math.floor(s / 60) + ":" + ("0" + s % 60).slice(-2) }
    function total(ms) { const s = Math.floor(ms / 1000), h = Math.floor(s / 3600); return h ? h + ":" + ("0" + Math.floor(s / 60) % 60).slice(-2) + ":" + ("0" + s % 60).slice(-2) : fmt(ms) }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 0
            // playlists outline
            Rectangle {
                Layout.preferredWidth: root.outlineOpen ? 110 : 0; Layout.fillHeight: true
                visible: root.outlineOpen
                color: Theme.panelAlt
                ListView {
                    id: lists
                    anchors.fill: parent
                    clip: true
                    model: AudioPlaylists.playlists
                    delegate: Rectangle {
                        required property var modelData
                        width: lists.width; height: modelData.folder ? Theme.rowHeight : 34
                        color: AudioPlaylists.currentPlaylist === modelData.uuid ? Theme.highlight : "transparent"
                        Row {
                            x: 6 + modelData.depth * 10; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                            Icon { name: modelData.folder ? "folder" : "playlist"; size: 12; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                            Column {
                                width: lists.width - 30 - modelData.depth * 10
                                Text { textFormat: Text.PlainText; text: modelData.name; color: Theme.text; font.pixelSize: Theme.small; width: parent.width; elide: Text.ElideRight }
                                Text {   // how many tracks and how long, each played once; "…" while files are still being read
                                    objectName: "audioListTotal"
                                    visible: !modelData.folder
                                    text: modelData.count + (modelData.count ? " · " + root.total(modelData.duration) + (modelData.known ? "" : "…") : "")
                                    color: Theme.textDim; font.pixelSize: Theme.tiny; width: parent.width; elide: Text.ElideRight
                                }
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: (e) => { if (!modelData.folder) AudioPlaylists.currentPlaylist = modelData.uuid; if (e.button === Qt.RightButton) plMenu.popup() }
                            onDoubleClicked: AudioPlaylists.playPlaylist(modelData.uuid)
                        }
                        Menu {
                            id: plMenu
                            MenuItem { text: qsTr("Play Playlist"); enabled: !modelData.folder; onTriggered: AudioPlaylists.playPlaylist(modelData.uuid) }
                            MenuItem { text: qsTr("Rename…"); onTriggered: { renameField.text = modelData.name; renameDialog.target = modelData.uuid; renameDialog.open() } }
                            MenuItem { text: qsTr("New Playlist in Folder"); enabled: modelData.folder; onTriggered: AudioPlaylists.createPlaylist(qsTr("Audio Playlist"), false, modelData.uuid) }
                            MenuItem { text: qsTr("Delete"); onTriggered: AudioPlaylists.deletePlaylist(modelData.uuid) }
                        }
                    }
                    Text { anchors.centerIn: parent; visible: lists.count === 0; text: qsTr("No playlists"); color: Theme.textDisabled; font.pixelSize: Theme.tiny }
                }
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.separator }
            }
            // tracks
            ListView {
                id: tracks
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                KeepPlace { view: tracks; items: AudioPlaylists.tracks; key: AudioPlaylists.currentPlaylist }
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: trow
                    required property var modelData
                    required property int index
                    width: tracks.width; height: Theme.rowHeight + 2
                    color: modelData.playing ? Theme.picked : index % 2 ? Theme.panel : Theme.panelAlt
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6
                        spacing: 6
                        Icon { name: trow.modelData.playing ? "speaker" : trow.modelData.sound ? "bell" : "audio"; size: 13; color: trow.modelData.missing ? Theme.err : Theme.textDim }
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: trow.modelData.name; color: trow.modelData.missing ? Theme.textDisabled : Theme.text; font.pixelSize: Theme.body; elide: Text.ElideRight }
                        Text { visible: tracks.width > 330; Layout.preferredWidth: 90; textFormat: Text.PlainText; text: trow.modelData.artist; color: Theme.textDim; font.pixelSize: Theme.small; elide: Text.ElideRight }
                        Text { visible: text.length > 0; text: ({ loop: "↻", count: "↻×" + trow.modelData.amount, time: "↻ " + trow.modelData.amount + "s" })[trow.modelData.playback] || ""; color: Theme.textDim; font.pixelSize: Theme.tiny }
                        Text { visible: !trow.modelData.playing && trow.modelData.duration > 0; text: root.fmt(trow.modelData.duration); color: Theme.textDim; font.pixelSize: Theme.tiny; font.family: Theme.font; font.features: Theme.digits }
                        Text { text: trow.modelData.sound ? qsTr("SFX") : ""; color: Theme.textDim; font.pixelSize: Theme.tiny }
                        Text { visible: trow.modelData.playing; text: root.fmt((MediaEngine.audioPosition - (trow.modelData.in || 0) * 1000) / (trow.modelData.rate || 1)) + " / " + root.fmt(trow.modelData.duration); color: "white"; font.pixelSize: Theme.tiny; font.family: Theme.font; font.features: Theme.digits }
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: (e) => e.button === Qt.RightButton ? tMenu.popup() : AudioPlaylists.play(trow.index)
                    }
                    Menu {
                        id: tMenu
                        objectName: "audioTrackMenu"
                        MenuItem { text: qsTr("Inspector…"); onTriggered: Screens.openWindow("mediaInspector:audio:" + trow.index) }
                        MenuItem { text: qsTr("Play"); onTriggered: AudioPlaylists.play(trow.index) }
                        MenuItem { text: qsTr("Tune"); checkable: true; checked: !trow.modelData.sound; onTriggered: AudioPlaylists.setTrackSound(trow.index, false) }
                        MenuItem { text: qsTr("Sound Effect"); checkable: true; checked: trow.modelData.sound; onTriggered: AudioPlaylists.setTrackSound(trow.index, true) }
                        Menu {
                            title: qsTr("Playback")
                            MenuItem { text: qsTr("Stop"); checkable: true; checked: trow.modelData.playback === "stop"; onTriggered: AudioPlaylists.setTrackPlayback(trow.index, "stop") }
                            MenuItem { text: qsTr("Loop"); checkable: true; checked: trow.modelData.playback === "loop"; onTriggered: AudioPlaylists.setTrackPlayback(trow.index, "loop") }
                            MenuItem { text: qsTr("Loop for Count…"); checkable: true; checked: trow.modelData.playback === "count"; onTriggered: loopDialog.ask(trow.index, "count", trow.modelData.amount || 2) }
                            MenuItem { text: qsTr("Loop for Time…"); checkable: true; checked: trow.modelData.playback === "time"; onTriggered: loopDialog.ask(trow.index, "time", trow.modelData.amount || 60) }
                        }
                        MenuItem { text: qsTr("Rename…"); onTriggered: { renameField.text = trow.modelData.name; renameDialog.target = "track:" + trow.index; renameDialog.open() } }
                        MenuItem { text: qsTr("Move Up"); enabled: trow.index > 0; onTriggered: AudioPlaylists.moveTrack(trow.index, trow.index - 1) }
                        MenuItem { text: qsTr("Move Down"); enabled: trow.index < tracks.count - 1; onTriggered: AudioPlaylists.moveTrack(trow.index, trow.index + 1) }
                        MenuItem { text: qsTr("Remove"); onTriggered: AudioPlaylists.removeTrack(trow.index) }
                    }
                }
                DropArea {
                    anchors.fill: parent
                    onDropped: (d) => { if (d.hasUrls) AudioPlaylists.addFiles(d.urls) }
                }
                Text {
                    anchors.centerIn: parent; width: parent.width - 20; visible: tracks.count === 0
                    text: AudioPlaylists.playlists.length ? qsTr("Drop audio files here or use + below") : qsTr("Click + above to create an audio playlist")
                    color: Theme.textDisabled; font.pixelSize: Theme.small; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                }
            }
        }
        // level of the Audio layer as it is heard (after volume and fades), left and right, on a 60 dB scale
        Column {
            id: meters
            objectName: "audioMeters"
            Layout.fillWidth: true; Layout.margins: 3
            spacing: 2
            Binding { target: MediaEngine; property: "metering"; value: meters.visible && root.Window.visibility !== Window.Minimized && root.Window.visibility !== Window.Hidden }
            Repeater {
                model: 2
                Rectangle {
                    required property int index
                    readonly property real db: MediaEngine.audioPeaks[index] > 0 ? 20 * Math.log10(MediaEngine.audioPeaks[index]) : -60
                    width: meters.width; height: 4; color: Theme.control
                    Rectangle { objectName: "audioLevel"; width: parent.width * Math.max(0, 1 + parent.db / 60); height: parent.height; color: parent.db > -3 ? Theme.err : parent.db > -12 ? Theme.warn : Theme.on }
                }
            }
        }
        // footer: outline toggle, add, behaviour, volume
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 30; color: Theme.toolbar
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 4; anchors.rightMargin: 6
                spacing: 4
                ShowControlsButton { iconName: "playlist"; active: root.outlineOpen; onClicked: root.outlineOpen = !root.outlineOpen; ToolTip.text: qsTr("Playlists") }
                ShowControlsButton { iconName: "plus"; onClicked: addMenu.popup(); ToolTip.text: qsTr("Add")
                    Menu {
                        id: addMenu
                        MenuItem { text: qsTr("Import Audio…"); onTriggered: fileDialog.open() }
                        MenuItem { text: qsTr("New Playlist"); onTriggered: root.addItem() }
                        MenuItem { text: qsTr("New Playlist Folder"); onTriggered: AudioPlaylists.createPlaylist(qsTr("New Folder"), true) }
                    }
                }
                ShowControlsCombo {
                    objectName: "audioBehavior"
                    implicitHeight: 22; implicitWidth: 96; font.pixelSize: Theme.small
                    readonly property var keys: ["stop", "next", "repeat", "random", "loop"]
                    model: [qsTr("Stop"), qsTr("Next"), qsTr("Loop Playlist"), qsTr("Random"), qsTr("Loop Track")]
                    currentIndex: Math.max(0, keys.indexOf(AudioPlaylists.behavior))
                    onActivated: AudioPlaylists.behavior = keys[currentIndex]
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Playback behaviour when a track ends")
                }
                ShowControlsButton { iconName: "x"; enabled: AudioPlaylists.effectPlaying; onClicked: AudioPlaylists.stopEffects(); ToolTip.text: qsTr("Stop Sound Effects") }
                Icon { name: "speaker"; size: 13; color: Theme.textDim }
                Slider { Layout.fillWidth: true; implicitHeight: 18; from: 0; to: 1; value: MediaEngine.audioVolume; onMoved: MediaEngine.audioVolume = value }
            }
        }
    }

    FileDialog {
        id: fileDialog
        title: qsTr("Import Audio")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Audio files (*.mp3 *.wav *.m4a *.aac *.flac *.ogg *.aif *.aiff *.opus *.wma)")]
        onAccepted: AudioPlaylists.addFiles(selectedFiles)
    }
    Dialog {
        id: loopDialog
        property int track
        property string mode
        function ask(t, m, amount) { track = t; mode = m; loopField.text = amount; open() }
        title: mode === "count" ? qsTr("Times to play") : qsTr("Seconds to loop")
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        ShowControlsField {
            id: loopField
            width: 220; selectByMouse: true
            validator: IntValidator { bottom: 1; top: 86400 }
            onAccepted: loopDialog.accept()
        }
        onOpened: { loopField.selectAll(); loopField.forceActiveFocus() }
        onAccepted: AudioPlaylists.setTrackPlayback(track, mode, Number(loopField.text) || 1)
    }
    Dialog {
        id: renameDialog
        objectName: "audioRename"
        property string target
        title: qsTr("Rename")
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        ShowControlsField { id: renameField; objectName: "renameField"; implicitWidth: 220; selectByMouse: true; onAccepted: renameDialog.accept() }
        onOpened: { renameField.selectAll(); renameField.forceActiveFocus() }
        onAccepted: target.startsWith("track:") ? AudioPlaylists.renameTrack(Number(target.slice(6)), renameField.text) : AudioPlaylists.renamePlaylist(target, renameField.text)
    }
}
