import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Check Playlist… (playlist menu, File menu): missing files, texts that run off the screen and fonts that are not
// installed, before the service. It only reads; a click on a line shows the slide in the main window, without triggering it.
ScreensToolWindow {
    id: check
    objectName: "playlistCheck"
    width: 620; height: 440
    minimumWidth: 420; minimumHeight: 240
    property string uuid
    property string name
    property var result: ({ items: 0, slides: 0, problems: [] })
    title: qsTr("Check Playlist: %1").arg(name)
    signal picked(string uuid, int item, int row)
    function ask(u) {
        const p = App.playlists.find(p => p.uuid === u)
        if (!p || p.folder) return
        uuid = u; name = p.name
        run()
        show(); raise(); requestActivate()
    }
    function run() { result = LibraryOps.checkPlaylist(uuid); list.currentIndex = -1 }
    function pick(i) { const p = result.problems[i]; if (p) { list.currentIndex = i; picked(uuid, p.item, p.row) } }
    Shortcut { sequence: "Escape"; onActivated: check.close() }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 14
        spacing: 10
        Text {
            objectName: "checkSummary"
            Layout.fillWidth: true
            text: check.result.problems.length === 0 ? qsTr("Nothing to fix") : check.result.problems.length === 1 ? qsTr("1 thing to look at") : qsTr("%1 things to look at").arg(check.result.problems.length)
            color: Theme.text; font.pixelSize: 15; font.weight: Font.DemiBold
        }
        ListView {
            id: list
            objectName: "checkList"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true; focus: true
            currentIndex: -1
            model: check.result.problems
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Keys.onReturnPressed: check.pick(currentIndex)
            Keys.onEnterPressed: check.pick(currentIndex)
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: ListView.view.width; height: 44
                color: ListView.isCurrentItem ? Theme.picked : hover.hovered ? Theme.highlight : "transparent"
                HoverHandler { id: hover }
                TapHandler { onTapped: { list.forceActiveFocus(); check.pick(index) } }
                Column {
                    anchors { left: parent.left; right: parent.right; margins: 10; verticalCenter: parent.verticalCenter }
                    spacing: 2
                    Text { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: modelData.text; color: modelData.kind === "font" ? Theme.text : Theme.warn; font.pixelSize: Theme.body }
                    Text { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: modelData.row >= 0 ? qsTr("%1, slide %2").arg(modelData.name).arg(modelData.row + 1) : modelData.name; color: Theme.textDim; font.pixelSize: Theme.small }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Text { Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("Looked at %1 items and %2 slides").arg(check.result.items).arg(check.result.slides); color: Theme.textDim; font.pixelSize: Theme.small }
            Button { objectName: "checkAgain"; text: qsTr("Check Again"); onClicked: check.run() }
            Button { text: qsTr("Close"); onClicked: check.close() }
        }
    }
}
