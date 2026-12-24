import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtMultimedia
import OpenPresenter

// Media Inspector (SPEC §3.6) for a cue of the Media Bin or a track of the Audio Bin (`bin` + `item`), or the media action of a slide (`path` + `cue`).
// Every change is stored at once and reaches the screens if the cue is on air.
ScreensToolWindow {
    id: win
    property string bin: "media"       // media | audio
    property string item               // id of the cue in its bin; it may move while this is open
    property var picked: []            // ids in the drop-down; empty = the whole playlist
    readonly property SlideRefs slides: SlideRefs { onGone: win.close() }
    readonly property string path: slides.path
    readonly property int cue: slides.cue
    property int tab: 0
    readonly property var m: { if (path) { if (slides.rev < 0) return undefined; return MediaPlaylists.slideMedia(path, cue) }
                               return all.find(i => idOf(i) === item) || ({}) }
    readonly property var all: bin === "audio" ? AudioPlaylists.tracks : MediaPlaylists.items
    readonly property var choices: picked.length ? all.filter(i => picked.indexOf(idOf(i)) >= 0) : all
    function idOf(i) { return bin === "audio" ? i.uuid : i.id }
    readonly property bool video: m.video === true
    readonly property bool audio: m.audio === true
    readonly property bool timed: video || audio
    readonly property var info: { if (MediaThumbs.revision < 0 || !m.file) return ({}); return audio ? ({ duration: m.length }) : MediaThumbs.info(m.file) }
    readonly property real length: info.duration || 0
    readonly property real outPoint: m.out > 0 && m.out > m.in ? m.out : length
    readonly property bool announced: !!m.uuid && MediaEngine.announcement.uuid === m.uuid
    readonly property bool onAir: announced || (!!m.uuid && (audio ? AudioPlaylists.playingTrack : MediaEngine.current.uuid) === m.uuid)
    function set(k, v) { if (path) { if (cue >= 0) MediaPlaylists.setSlideMedia(path, cue, k, v) } else if (m.index >= 0) (audio ? AudioPlaylists.setTrack : MediaPlaylists.setItem)(m.index, k, v) }
    function clock(s) { s = Math.max(0, s || 0); const f = Math.floor(s % 1 * 100); return Math.floor(s / 60) + ":" + ("0" + Math.floor(s % 60)).slice(-2) + "." + ("0" + f).slice(-2) }
    function open(slidePath, slideCue) { slides.set(slidePath, slideCue); show(); raise() }
    // list: the cues to inspect, the first one shown; with one alone the drop-down has the whole playlist
    function openBin(which, list) {
        if (!list.length) return
        slides.set("", -1); bin = which
        picked = list.length > 1 ? list.map(idOf) : []
        item = idOf(list[0])
        if (which === "audio" && (tab === 2 || tab === 3)) tab = 0   // no pictures there
        show(); raise()
    }

    width: 940; height: 620
    title: qsTr("Media Inspector") + (m.name ? " — " + m.name : "")
    onVisibleChanged: if (!visible) local.stop()

    // the preview has its own decoder, muted: looking at a cue never changes what is on air
    MediaPlayer { id: local; source: win.visible && win.timed && win.m.url ? win.m.url : ""; videoOutput: preview
                  audioOutput: win.audio ? quiet : null }
    AudioOutput { id: quiet; muted: true; volume: 0 }   // a sound without an output does not run

    component Head: Text { textFormat: Text.PlainText; color: Theme.textDim; font.pixelSize: Theme.tiny; font.bold: true; Layout.topMargin: 8 }
    component Num: ScreensNumber { property string key; property real scale100: 1; Layout.fillWidth: false; implicitWidth: 80; decimals: 2; from: 0; value: win.m[key] || 0; onCommitted: (v) => win.set(key, v) }
    component Tick: CheckBox { property string key; font.pixelSize: Theme.small; checked: win.m[key] === true; onToggled: win.set(key, checked) }
    component Pick: ComboBox { property string key; property var values: []; Layout.fillWidth: true; currentIndex: Math.max(0, values.indexOf(win.m[key])); onActivated: (i) => win.set(key, values[i]) }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // preview, transport, item picker
        ColumnLayout {
            Layout.preferredWidth: 460; Layout.fillHeight: true; Layout.margins: 12
            spacing: 6
            ComboBox {
                objectName: "inspectorItems"
                visible: !win.path; Layout.fillWidth: true
                model: win.choices.map(i => i.name)
                currentIndex: win.choices.findIndex(i => win.idOf(i) === win.item)
                onActivated: (i) => win.item = win.idOf(win.choices[i])
            }
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: width * 9 / 16
                color: "black"; clip: true
                MediaView { id: still; anchors.fill: parent; visible: !preview.visible; sink: false; content: win.m.uuid && !win.audio ? Object.assign({ source: win.m.url }, win.m) : null
                            poster: { if (MediaThumbs.revision < 0 || !win.m.file) return ""; return MediaThumbs.thumb(win.m.file) } }
                VideoOutput {
                    id: preview
                    visible: win.video && local.playbackState !== MediaPlayer.StoppedState
                    readonly property rect f: Qt.rect(still.frame.x, still.frame.y, still.frame.width, still.frame.height)
                    x: f.x; y: f.y; width: f.width; height: f.height
                    fillMode: win.m.scaling === "stretch" || win.m.scaling === "custom" ? VideoOutput.Stretch : VideoOutput.PreserveAspectFit
                }
                Icon { anchors.centerIn: parent; visible: win.audio && !win.m.missing; name: "audio"; size: 72; color: Theme.iconIdle }
                Text { anchors.centerIn: parent; visible: win.m.missing === true; text: qsTr("File not found"); color: Theme.err }
                Rectangle { visible: win.onAir; anchors { right: parent.right; top: parent.top; margins: 6 } width: airText.implicitWidth + 10; height: 18; color: Theme.live
                            Text { id: airText; anchors.centerIn: parent; text: qsTr("LIVE"); font.pixelSize: Theme.tiny; font.bold: true; color: "black" } }
            }
            Item {   // scrubber with the in / out range
                visible: win.timed
                Layout.fillWidth: true; Layout.preferredHeight: 28
                readonly property real k: width / Math.max(0.01, win.length)
                Rectangle { anchors.fill: parent; anchors.topMargin: 6; anchors.bottomMargin: 6; color: Theme.control }
                WaveformView { objectName: "waveform"; anchors.fill: parent; anchors.topMargin: 7; anchors.bottomMargin: 7; color: Theme.textDim
                               file: win.visible && win.audio && win.m.file ? win.m.file : "" }
                Rectangle { x: (win.m.in || 0) * parent.k; width: Math.max(2, (win.outPoint - (win.m.in || 0)) * parent.k); y: 6; height: parent.height - 12; color: Qt.alpha(Theme.select, 0.35); border.color: Theme.select }
                Repeater { model: win.m.markers || []; Rectangle { x: modelData.time * parent.k - 1; width: 3; height: 8; color: modelData.color } }
                Rectangle { x: local.position / 1000 * parent.k - 1; width: 2; height: parent.height; color: Theme.live }
                MouseArea { anchors.fill: parent; onPressed: (e) => go(e.x); onPositionChanged: (e) => go(e.x)
                            function go(x) { if (local.playbackState === MediaPlayer.StoppedState) local.pause(); local.position = Math.max(0, Math.min(1, x / width)) * win.length * 1000 } }
            }
            RowLayout {
                visible: win.timed
                ToolButtonPP { iconName: "begin"; showLabel: false; implicitWidth: 28; onClicked: local.position = (win.m.in || 0) * 1000 }
                ToolButtonPP { iconName: local.playbackState === MediaPlayer.PlayingState ? "pause" : "play"; showLabel: false; implicitWidth: 28
                               onClicked: local.playbackState === MediaPlayer.PlayingState ? local.pause() : local.play() }
                Text { text: win.clock(local.position / 1000); color: Theme.text; font.family: Theme.font; font.features: Theme.digits; font.pixelSize: Theme.small }
                Item { Layout.fillWidth: true }
                Button { text: qsTr("Set In"); implicitHeight: 24; font.pixelSize: Theme.small; onClicked: win.set("in", local.position / 1000) }
                Button { text: qsTr("Set Out"); implicitHeight: 24; font.pixelSize: Theme.small; onClicked: win.set("out", local.position / 1000) }
                Text { text: "-" + win.clock(win.outPoint - local.position / 1000); color: Theme.textDim; font.family: Theme.font; font.features: Theme.digits; font.pixelSize: Theme.small }
            }
            Text { visible: win.timed; text: qsTr("The preview is silent and separate from the live output."); color: Theme.textDisabled; font.pixelSize: Theme.tiny }
            Item { Layout.fillHeight: true }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }

        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 12
            spacing: 6
            TabBar {
                id: tabs
                Layout.fillWidth: true
                currentIndex: win.tab
                onCurrentIndexChanged: if (win.tab !== currentIndex) win.tab = currentIndex
                Repeater { model: [qsTr("Information"), qsTr("Properties"), qsTr("Transition"), qsTr("Effects"), qsTr("Audio")]
                           TabButton { text: modelData; font.pixelSize: Theme.small; enabled: index < 2 || (index < 4 ? !win.audio : win.timed); width: implicitWidth + 8 } }
            }
            ScrollView {
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                enabled: !!win.m.uuid
                StackLayout {
                    width: parent.width
                    currentIndex: win.tab
                    // each page keeps its own height
                    height: children[currentIndex] ? children[currentIndex].implicitHeight : 0

                    ColumnLayout {   // Information
                        ScreensField { label: qsTr("Name"); TextField { Layout.fillWidth: true; implicitHeight: 24; font.pixelSize: Theme.small; color: Theme.text; text: win.m.name || ""; onEditingFinished: if (text !== win.m.name) win.set("name", text) } }
                        Head { text: qsTr("Details") }
                        Repeater {
                            model: [[qsTr("Codec"), win.info.codec], [qsTr("Resolution"), win.info.width > 0 ? win.info.width + " × " + win.info.height : ""],
                                    [qsTr("Frame Rate"), win.info.fps > 0 ? Number(win.info.fps).toFixed(2) : ""], [qsTr("Artist"), win.m.artist], [qsTr("Duration"), win.timed ? win.clock(win.length) : ""],
                                    [qsTr("Audio"), win.video ? (win.info.audio ? qsTr("Yes") : qsTr("No")) : ""], [qsTr("Size"), win.info.size > 0 ? (win.info.size / 1048576).toFixed(1) + " MB" : ""]].filter(r => !!r[1])
                            ScreensField { label: modelData[0]; Text { textFormat: Text.PlainText; text: modelData[1]; color: Theme.text; font.pixelSize: Theme.small } }
                        }
                        ScreensField { label: qsTr("File"); Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: win.m.file || qsTr("Not found"); color: win.m.file ? Theme.text : Theme.err; font.pixelSize: Theme.small; wrapMode: Text.WrapAnywhere } }
                    }

                    ColumnLayout {   // Properties
                        ScreensField { visible: !win.audio; label: qsTr("Layer"); Pick { key: "foreground"; values: [false, true]; model: [qsTr("Background"), qsTr("Foreground")] } }
                        ScreensField { visible: !win.audio; label: qsTr("Scaling"); Pick { key: "scaling"; values: ["fit", "fill", "stretch", "custom"]; model: [qsTr("Scale to Fit"), qsTr("Scale to Fill"), qsTr("Stretch to Fill"), qsTr("Custom")] }
                                       Tick { key: "blur"; text: qsTr("Blur background") } }
                        ScreensField {
                            visible: win.m.scaling === "custom"; label: qsTr("X / Y / W / H")
                            Num { key: "boundsX"; from: -9999; decimals: 0; implicitWidth: 58 } Num { key: "boundsY"; from: -9999; decimals: 0; implicitWidth: 58 }
                            Num { key: "boundsW"; from: 1; decimals: 0; implicitWidth: 58 } Num { key: "boundsH"; from: 1; decimals: 0; implicitWidth: 58 }
                            Num { key: "customRotation"; from: -360; to: 360; decimals: 0; implicitWidth: 52; suffix: "°" }
                        }
                        ScreensField {
                            visible: !win.audio; label: qsTr("Alignment")
                            Grid {
                                columns: 3; spacing: 2
                                Repeater {
                                    model: [1, 2, 3, 8, 0, 4, 7, 6, 5]   // Media.ScaleAlignment, row by row
                                    Rectangle { required property int modelData; width: 20; height: 14; color: win.m.align === modelData ? Theme.select : Theme.control
                                                MouseArea { anchors.fill: parent; onClicked: win.set("align", parent.modelData) } }
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }
                        ScreensField {
                            visible: !win.audio; label: qsTr("Rotation")
                            ComboBox { Layout.preferredWidth: 80; model: ["0°", "90°", "180°", "270°"]; currentIndex: (win.m.rotation || 0) / 90; onActivated: (i) => win.set("rotation", i * 90) }
                            Tick { key: "flipH"; text: qsTr("Flip H") } Tick { key: "flipV"; text: qsTr("Flip V") }
                        }
                        ScreensField {
                            visible: !win.audio; label: qsTr("Crop L / T / R / B")
                            Tick { key: "crop" }
                            Repeater { model: ["cropL", "cropT", "cropR", "cropB"]; Num { key: modelData; decimals: 0; implicitWidth: 56; enabled: win.m.crop === true } }
                        }
                        ScreensField { visible: win.audio; label: qsTr("Type"); Pick { key: "sound"; values: [false, true]; model: [qsTr("Tune"), qsTr("Sound Effect")] } }
                        Head { visible: win.timed; text: qsTr("Playback") }
                        ScreensField {
                            visible: win.timed; label: qsTr("Behavior")
                            Pick { key: "behavior"; values: [0, 1, 2, 3]; model: [qsTr("Stop"), qsTr("Loop"), qsTr("Loop for Count"), qsTr("Loop for Time")] }
                            Num { visible: win.m.behavior === 2; key: "loopCount"; from: 1; to: 9999; decimals: 0; implicitWidth: 56 }
                            Num { visible: win.m.behavior === 3; key: "loopTime"; suffix: "s"; decimals: 1 }
                        }
                        ScreensField { visible: win.video && win.m.behavior > 0; label: qsTr("Soft Loop"); Tick { key: "softLoop" } Num { key: "softLoopDuration"; suffix: "s"; decimals: 1; enabled: win.m.softLoop === true } }
                        ScreensField { visible: win.video && win.m.behavior !== 1; label: qsTr("End Behavior")
                                       Pick { key: "end"; values: [0, 1, 2, 3, 4]; model: [qsTr("Stop"), qsTr("Stop on Black"), qsTr("Stop on Clear"), qsTr("Fade to Black"), qsTr("Fade to Clear")] } }
                        ScreensField { visible: win.video; label: qsTr("Re-Trigger"); Pick { key: "retrigger"; values: [3, 1, 2]; model: [qsTr("Automatic"), qsTr("Always"), qsTr("Never")] } }
                        ScreensField {
                            visible: win.timed; label: qsTr("In / Out")
                            Num { key: "in"; suffix: "s"; to: win.length > 0 ? win.length : 1e6 }
                            Num { suffix: "s"; value: win.outPoint; onCommitted: (v) => win.set("out", v); to: win.length > 0 ? win.length : 1e6 }
                            Button { text: qsTr("Reset"); implicitHeight: 22; font.pixelSize: Theme.small; enabled: win.m.in > 0 || win.m.out > 0; onClicked: { win.set("in", 0); win.set("out", 0) } }
                        }
                        ScreensField { visible: win.timed; label: qsTr("Fade In / Out")
                                       Tick { key: "fadeIn" } Num { key: "fadeInDuration"; suffix: "s"; decimals: 1; implicitWidth: 64; enabled: win.m.fadeIn === true }
                                       Tick { key: "fadeOut" } Num { key: "fadeOutDuration"; suffix: "s"; decimals: 1; implicitWidth: 64; enabled: win.m.fadeOut === true } }
                        ScreensField { visible: win.timed; label: qsTr("Play Rate")
                                       Slider { Layout.fillWidth: true; from: 0.25; to: 4; value: win.m.rate || 1; onMoved: win.set("rate", Math.round(value * 20) / 20) }
                                       Num { key: "rate"; from: 0.1; to: 8; suffix: "×" } }
                        ScreensField { visible: win.timed; label: qsTr("Duration"); Text { text: win.clock((win.outPoint - (win.m.in || 0)) / (win.m.rate || 1)); color: Theme.text; font.pixelSize: Theme.small } }
                        Head { visible: win.video; text: qsTr("Playback Markers") }
                        Repeater {
                            model: win.video ? (win.m.markers || []).length : 0
                            RowLayout {
                                id: mk
                                required property int index
                                readonly property var k: win.m.markers[index] || ({})
                                function put(key, v) { const l = win.m.markers.slice(); l[index] = Object.assign({}, l[index]); l[index][key] = v; win.set("markers", l) }
                                Rectangle { width: 16; height: 16; color: mk.k.color || "white"; MouseArea { anchors.fill: parent; onClicked: { markColor.at = mk.index; markColor.selectedColor = mk.k.color; markColor.open() } } }
                                TextField { Layout.fillWidth: true; implicitHeight: 24; font.pixelSize: Theme.small; color: Theme.text; text: mk.k.name || ""; onEditingFinished: if (text !== mk.k.name) mk.put("name", text) }
                                ScreensNumber { Layout.fillWidth: false; decimals: 2; from: 0; suffix: "s"; value: mk.k.time || 0; onCommitted: (v) => mk.put("time", v) }
                                Button { text: (mk.k.actions || []).length ? qsTr("Actions (%1)").arg(mk.k.actions.length) : qsTr("Actions…"); implicitHeight: 24; font.pixelSize: Theme.small; onClicked: { markActions.at = mk.index; markActions.open() } }
                                ToolButtonPP { iconName: "play"; showLabel: false; implicitWidth: 22; implicitHeight: 20; enabled: win.onAir; ToolTip.text: qsTr("Jump there on air"); onClicked: MediaEngine.seek(win.announced ? "announcements" : "media", mk.k.time * 1000) }
                                ToolButtonPP { iconName: "x"; showLabel: false; implicitWidth: 22; implicitHeight: 20; onClicked: { const l = win.m.markers.slice(); l.splice(mk.index, 1); win.set("markers", l) } }
                            }
                        }
                        Button { visible: win.video; text: qsTr("Add Marker at the Playhead"); implicitHeight: 24; font.pixelSize: Theme.small
                                 onClicked: win.set("markers", (win.m.markers || []).concat([{ time: local.position / 1000, name: qsTr("Marker %1").arg((win.m.markers || []).length + 1), color: "#F5A623" }])) }
                        ScreensField { label: qsTr("Delay"); Num { key: "delay"; suffix: "s"; decimals: 1 } Item { Layout.fillWidth: true } }
                    }

                    ColumnLayout {   // Transition
                        readonly property var t: win.m.transition || ({})
                        id: tr
                        RadioButton { text: qsTr("Global media transition (%1)").arg(Theme.plain(Transitions.label(Transitions.media))); checked: !tr.t.type; onClicked: win.set("transition", ({})) }
                        RadioButton { text: tr.t.type ? qsTr("This cue: %1").arg(Theme.plain(Transitions.label(tr.t))) : qsTr("This cue's own"); checked: !!tr.t.type; onClicked: if (!tr.t.type) win.set("transition", Transitions.media) }
                        Button { text: qsTr("Choose Transition…"); implicitHeight: 26; onClicked: { picker.value = tr.t; picker.show(); picker.raise() } }
                    }

                    ColumnLayout {   // Effects
                        id: fxPage
                        readonly property var list: win.m.effects || []
                        function put(i, k, v) { const l = list.slice(); l[i] = Object.assign({}, l[i]); l[i][k] = v; win.set("effects", l) }
                        RowLayout {
                            ComboBox { id: fxType; Layout.fillWidth: true; model: MediaPlaylists.effectTypes.map(t => t.name) }
                            Button { text: qsTr("Add"); implicitHeight: 24; enabled: fxPage.list.length < 8
                                     onClicked: win.set("effects", fxPage.list.concat([Object.assign({ enabled: true }, MediaPlaylists.effectTypes[fxType.currentIndex])])) }
                        }
                        Repeater {
                            model: fxPage.list.length
                            Rectangle {
                                required property int index
                                readonly property var e: fxPage.list[index] || ({})
                                Layout.fillWidth: true; Layout.preferredHeight: 64; color: Theme.panelAlt
                                ColumnLayout {
                                    anchors.fill: parent; anchors.margins: 4; spacing: 0
                                    RowLayout {
                                        CheckBox { checked: e.enabled === true; onToggled: fxPage.put(index, "enabled", checked) }
                                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: e.name + (e.mode ? "" : qsTr("  (from another program: kept, not drawn)")); color: Theme.text; font.pixelSize: Theme.small; elide: Text.ElideRight }
                                        ToolButtonPP { iconName: "chevron"; rotation: 180; showLabel: false; implicitWidth: 22; implicitHeight: 20; enabled: index > 0
                                                       onClicked: { const l = fxPage.list.slice(); l.splice(index - 1, 0, l.splice(index, 1)[0]); win.set("effects", l) } }
                                        ToolButtonPP { iconName: "x"; showLabel: false; implicitWidth: 22; implicitHeight: 20; onClicked: { const l = fxPage.list.slice(); l.splice(index, 1); win.set("effects", l) } }
                                    }
                                    RowLayout {
                                        visible: e.mode > 0
                                        Slider { Layout.fillWidth: true; Layout.leftMargin: 26; from: 0; to: 1; value: e.amount || 0; onMoved: fxPage.put(index, "amount", value) }
                                        Text { text: Math.round((e.amount || 0) * 100) + "%"; color: Theme.textDim; font.pixelSize: Theme.tiny; Layout.preferredWidth: 32 }
                                        Rectangle { visible: e.hasColor === true; width: 22; height: 16; color: e.color || "white"; border.color: Theme.controlPressed
                                                    MouseArea { anchors.fill: parent; onClicked: { fxColor.at = index; fxColor.selectedColor = e.color; fxColor.open() } } }
                                    }
                                }
                            }
                        }
                        Text { visible: fxPage.list.length === 0; text: qsTr("No effects"); color: Theme.textDisabled; font.pixelSize: Theme.small }
                    }

                    ColumnLayout {   // Audio
                        ScreensField { label: qsTr("Volume")
                                       Slider { Layout.fillWidth: true; from: 0; to: 1; value: win.m.volume === undefined ? 1 : win.m.volume; onMoved: win.set("volume", value) }
                                       Text { text: Math.round((win.m.volume === undefined ? 1 : win.m.volume) * 100) + "%"; color: Theme.text; font.pixelSize: Theme.small } }
                        Text { Layout.fillWidth: true; text: qsTr("Per-channel levels and routing are not available: the audio backend plays the file's own mix."); color: Theme.textDisabled; font.pixelSize: Theme.tiny; wrapMode: Text.Wrap }
                    }
                }
            }
        }
    }
    Popup {   // actions run when the video passes the marker
        id: markActions
        objectName: "markActions"
        property int at: -1
        readonly property var mark: (win.m.markers || [])[at] || ({})
        anchors.centerIn: parent
        width: Math.min(parent.width - 20, 640); height: 320
        modal: true; padding: 8
        background: Rectangle { color: Theme.panelAlt; border.color: Theme.controlHover }
        ActionListEditor {
            anchors.fill: parent
            actions: markActions.mark.actions || []
            onEdited: (list) => { const l = win.m.markers.slice(); l[markActions.at] = Object.assign({}, l[markActions.at], { actions: list }); win.set("markers", l) }
        }
    }
    ColorDialog { id: markColor; property int at: -1; onAccepted: { const l = win.m.markers.slice(); l[at] = Object.assign({}, l[at], { color: selectedColor }); win.set("markers", l) } }
    ColorDialog { id: fxColor; property int at: -1; onAccepted: fxPage.put(at, "color", selectedColor) }
    TransitionWindow { id: picker; visible: false; which: "custom"; onPicked: (t) => win.set("transition", t) }
}
