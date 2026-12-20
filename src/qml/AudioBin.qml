import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt.labs.folderlistmodel
import Ambon

// Audio Bin (Show Controls ▸ Audio): tracks from the media folder, click to play on the Audio layer.
Item {
    id: root
    FolderListModel {
        id: files
        folder: "file://" + App.proRoot + "/Media"
        nameFilters: ["*.mp3", "*.wav", "*.m4a", "*.aac", "*.flac", "*.ogg", "*.aif", "*.aiff", "*.opus"]
        showDirs: false
        caseSensitive: false
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        ListView {
            id: list
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            model: files
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                width: list.width; height: Theme.rowHeight
                readonly property bool playing: App.audioSource === fileUrl.toString()
                color: playing ? Theme.select : index % 2 ? Theme.panel : Theme.panelAlt
                Icon { id: note; name: playing ? "speaker" : "audio"; size: 14; x: 8; anchors.verticalCenter: parent.verticalCenter; color: Theme.textDim }
                Text { anchors.left: note.right; anchors.leftMargin: 6; anchors.verticalCenter: parent.verticalCenter; text: fileBaseName; color: Theme.text; font.pixelSize: Theme.body; elide: Text.ElideRight; width: parent.width - 40 }
                MouseArea { anchors.fill: parent; onClicked: App.triggerAudio(fileUrl.toString()) }
            }
            Text { anchors.centerIn: parent; visible: files.count === 0; text: qsTr("Drop audio files into\n%1").arg(App.proRoot + "/Media"); color: Theme.textDisabled; horizontalAlignment: Text.AlignHCenter; font.pixelSize: Theme.small }
        }
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 30; color: Theme.toolbar
            RowLayout {
                anchors.fill: parent; anchors.margins: 4
                Icon { name: "speaker"; size: 14; color: Theme.textDim }
                Slider { Layout.fillWidth: true; from: 0; to: 1; value: MediaEngine.audioVolume; onMoved: MediaEngine.audioVolume = value }
            }
        }
    }
}
