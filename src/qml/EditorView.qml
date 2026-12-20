import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Ambon

// Edit mode (SPEC §3.2): slide navigator | canvas | inspector. Inspector tabs filled in progressively.
Rectangle {
    id: root
    color: Theme.window
    property string path
    property int cue: -1
    SlidesModel { id: slides; path: root.path }
    onPathChanged: cue = slides.count ? slides.cueAt(0) : -1

    RowLayout {
        anchors.fill: parent
        spacing: 0
        ListView {
            id: nav
            Layout.preferredWidth: 190; Layout.fillHeight: true
            clip: true
            model: slides
            spacing: 6
            topMargin: 6
            ScrollBar.vertical: ScrollBar {}
            delegate: SlideTile {
                x: 8; width: nav.width - 16; height: (width) * 9 / 16 + 20
                path: root.path; cue: model.cue; number: model.number; group: model.group; groupColor: model.groupColor
                selected: root.cue === model.cue
                onClicked: root.cue = model.cue
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            SlideView {
                id: canvas
                objectName: "editCanvas"
                anchors.centerIn: parent
                width: Math.min(parent.width - 40, (parent.height - 40) * 16 / 9)
                height: width * 9 / 16
                path: root.path; cue: root.cue
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }
        Rectangle {
            Layout.preferredWidth: 280; Layout.fillHeight: true
            color: Theme.panel
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 10
                Text { text: qsTr("Text"); color: Theme.text; font.weight: Font.DemiBold }
                TextArea {
                    id: textEdit
                    objectName: "editText"
                    Layout.fillWidth: true; Layout.preferredHeight: 200
                    color: Theme.text; wrapMode: TextEdit.Wrap
                    background: Rectangle { color: Theme.control; radius: 4 }
                    text: slides.count && root.cue >= 0 ? slides.data(slides.index(slides.rowOfCue(root.cue), 0), 264) || "" : ""
                }
                Button { text: qsTr("Apply"); onClicked: SlideOps.setText(root.path, root.cue, textEdit.text) }
                Item { Layout.fillHeight: true }
            }
        }
    }
}
