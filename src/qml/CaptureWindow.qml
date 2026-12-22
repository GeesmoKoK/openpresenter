import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// Capture Settings (SPEC §4.20): preset, source screen, destination, format, Start / Stop.
ScreensToolWindow {
    id: win
    width: 520; height: 470
    title: qsTr("Capture Settings")
    readonly property var s: Capture.settings
    readonly property var screens: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("audience", false).concat(Screens.screensOfType("stage", false)) }
    readonly property var sizes: [[1280, 720], [1920, 1080], [2560, 1440], [3840, 2160]]

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 14
        spacing: 8
        ScreensField {
            label: qsTr("Preset")
            ComboBox { id: preset; Layout.fillWidth: true; enabled: !Capture.active; model: Capture.presets.map(p => p.name); displayText: count ? currentText : qsTr("No presets"); onActivated: (i) => Capture.loadPreset(Capture.presets[i].uuid) }
            Button { text: qsTr("Save As…"); implicitHeight: 24; onClicked: saveAs.open() }
            Button { text: qsTr("Delete"); implicitHeight: 24; enabled: preset.count > 0; onClicked: Capture.deletePreset(Capture.presets[preset.currentIndex].uuid) }
        }
        ScreensField { label: qsTr("Source"); ComboBox { Layout.fillWidth: true; enabled: !Capture.active; model: win.screens.map(x => x.name); currentIndex: win.screens.findIndex(x => x.uuid === win.s.screen); onActivated: (i) => Capture.set("screen", win.screens[i].uuid) } }
        ScreensField {
            label: qsTr("Destination")
            ComboBox {
                id: dest
                Layout.fillWidth: true
                model: [qsTr("Disk"), qsTr("RTMP — the media backend only writes files"), qsTr("Resi — needs the vendor's service")]
                delegate: ItemDelegate { width: dest.width; text: modelData; enabled: index === 0; highlighted: dest.highlightedIndex === index }
                onActivated: currentIndex = 0
            }
        }
        ScreensField {
            label: qsTr("Save To")
            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: win.s.folder; color: Theme.text; font.pixelSize: Theme.small; elide: Text.ElideMiddle }
            Button { text: qsTr("Choose…"); implicitHeight: 24; enabled: !Capture.active; onClicked: folderDialog.open() }
        }
        ScreensField { label: qsTr("Container"); ComboBox { Layout.fillWidth: true; enabled: !Capture.active; model: ["MOV", "MP4"]; currentIndex: win.s.container - 1; onActivated: (i) => Capture.set("container", i + 1) } }
        ScreensField {
            label: qsTr("Codec")
            ComboBox {
                id: codec
                Layout.fillWidth: true
                enabled: !Capture.active
                property var list: []
                Component.onCompleted: list = Capture.codecs()
                model: list.map(c => c.name)
                currentIndex: Math.max(0, list.findIndex(c => c.id === win.s.codec))
                delegate: ItemDelegate { width: codec.width; text: modelData + (codec.list[index].reason ? " — " + codec.list[index].reason : ""); enabled: codec.list[index].enabled; highlighted: codec.highlightedIndex === index }
                onActivated: (i) => { if (list[i].enabled) Capture.set("codec", list[i].id) }
            }
        }
        ScreensField {
            label: qsTr("Resolution")
            ComboBox { Layout.fillWidth: true; enabled: !Capture.active; model: win.sizes.map(x => x[0] + " × " + x[1]).concat([qsTr("Custom")])
                       currentIndex: { const i = win.sizes.findIndex(x => x[0] === win.s.width && x[1] === win.s.height); return i < 0 ? win.sizes.length : i }
                       onActivated: (i) => { if (i < win.sizes.length) { Capture.set("width", win.sizes[i][0]); Capture.set("height", win.sizes[i][1]) } } }
            ScreensNumber { Layout.fillWidth: false; enabled: !Capture.active; from: 16; to: 7680; value: win.s.width; onCommitted: (v) => Capture.set("width", v) }
            ScreensNumber { Layout.fillWidth: false; enabled: !Capture.active; from: 16; to: 7680; value: win.s.height; onCommitted: (v) => Capture.set("height", v) }
        }
        ScreensField { label: qsTr("Frame Rate"); ComboBox { Layout.fillWidth: true; enabled: !Capture.active; model: ["24", "25", "29.97", "30", "50", "59.94", "60"]; currentIndex: win.s.fps - 1; onActivated: (i) => Capture.set("fps", i + 1) } }
        ScreensField { label: qsTr("Video Bitrate"); ScreensNumber { enabled: !Capture.active; from: 100; to: 200000; value: win.s.bitrate; onCommitted: (v) => Capture.set("bitrate", v) } Text { text: "kbit/s"; color: Theme.textDim; font.pixelSize: Theme.small } }
        Text { text: qsTr("Records the picture and the sound of the Media and Audio layers. The picture stops while the main window is minimized."); color: Theme.textDim; font.pixelSize: Theme.tiny; Layout.fillWidth: true; wrapMode: Text.Wrap }
        Item { Layout.fillHeight: true }
        RowLayout {
            Rectangle { width: 10; height: 10; radius: 5; color: Capture.statusColor }
            Text { Layout.fillWidth: true; elide: Text.ElideMiddle; color: Capture.status === "error" ? Theme.err : Theme.textDim; font.pixelSize: Theme.small
                   textFormat: Text.PlainText; text: Capture.error || (Capture.active ? Qt.formatTime(new Date(0, 0, 0, 0, 0, Capture.elapsed), "HH:mm:ss") + (Capture.status === "dropping" ? "  " + qsTr("dropping frames") : "") : Capture.file ? qsTr("Saved: %1").arg(Capture.file) : "") }
            Button { objectName: "captureStart"; text: Capture.active ? qsTr("Stop Capture") : qsTr("Start Capture"); onClicked: Capture.active ? Capture.stop() : Capture.start() }
        }
    }
    FolderDialog { id: folderDialog; title: qsTr("Save To"); onAccepted: Capture.set("folder", String(selectedFolder)) }
    Dialog {
        id: saveAs
        title: qsTr("Save Preset"); anchors.centerIn: parent; modal: true; standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: presetName; width: 220; placeholderText: qsTr("Name"); color: Theme.text }
        onAccepted: Capture.savePreset(presetName.text)
    }
}
