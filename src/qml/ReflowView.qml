import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Ambon

// Reflow mode (SPEC §3.3): the whole presentation as editable text, one block per slide.
Rectangle {
    id: root
    color: Theme.window
    property string path
    SlidesModel { id: slides; path: root.path }

    ListView {
        id: list
        anchors.fill: parent; anchors.margins: 12
        clip: true
        spacing: 8
        model: slides
        ScrollBar.vertical: ScrollBar {}
        delegate: RowLayout {
            width: list.width
            spacing: 10
            Rectangle { Layout.preferredWidth: 6; Layout.fillHeight: true; color: model.groupColor }
            ColumnLayout {
                Layout.fillWidth: true
                Text { text: model.number + "  " + model.group; color: Theme.textDim; font.pixelSize: Theme.small; font.bold: true }
                TextArea {
                    Layout.fillWidth: true
                    text: model.text
                    color: Theme.text; wrapMode: TextEdit.Wrap
                    font.pixelSize: 14
                    background: Rectangle { color: Theme.panel; radius: 4 }
                    onEditingFinished: if (text !== model.text) SlideOps.setText(root.path, model.cue, text)
                }
            }
            SlideView { Layout.preferredWidth: 192; Layout.preferredHeight: 108; path: root.path; cue: model.cue }
        }
    }
}
