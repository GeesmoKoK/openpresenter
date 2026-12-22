import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Quick Search (Ctrl+F, SPEC §1.3): presentation names and slide text across all libraries.
// Enter opens the selection, Ctrl+Enter adds it to the selected playlist.
Popup {
    id: root
    parent: Overlay.overlay
    x: Math.round((parent.width - width) / 2); y: 60
    width: 560; height: 440
    modal: true; focus: true
    padding: 0
    property var results: []
    background: Rectangle { color: Theme.panelAlt; radius: 8; border.color: Theme.separator }
    onOpened: { field.selectAll(); field.forceActiveFocus() }
    Timer { id: debounce; interval: 150; onTriggered: { root.results = QuickSearch.search(field.text); list.currentIndex = 0 } }

    function openCurrent(add) {
        const r = results[list.currentIndex]
        if (!r) return
        if (add) { if (App.currentPlaylist) App.addToPlaylist(r.path, App.selectedItem >= 0 ? App.selectedItem + 1 : -1) }
        else App.selectedPath = r.path
        if (!add) root.close()
    }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10
        spacing: 8
        RowLayout {
            Icon { name: "search"; size: 18; color: Theme.textDim }
            TextField {
                id: field
                objectName: "quickSearchField"
                Layout.fillWidth: true
                placeholderText: qsTr("Search presentations and lyrics")
                color: Theme.text; font.pixelSize: 15
                background: Rectangle { color: Theme.control; radius: 5 }
                onTextChanged: debounce.restart()
                Keys.onUpPressed: list.decrementCurrentIndex()
                Keys.onDownPressed: list.incrementCurrentIndex()
                Keys.onReturnPressed: (e) => root.openCurrent(e.modifiers & Qt.ControlModifier)
                Keys.onEnterPressed: (e) => root.openCurrent(e.modifiers & Qt.ControlModifier)
            }
        }
        ListView {
            id: list
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            model: root.results
            highlightMoveDuration: 0
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                width: list.width; height: col.implicitHeight + 10
                color: ListView.isCurrentItem ? Theme.select : ma.containsMouse ? Theme.control : "transparent"
                radius: 4
                Icon { id: ic; name: "doc"; size: 14; x: 8; y: 7; color: parent.ListView.isCurrentItem ? "white" : Theme.textDim }
                Column {
                    id: col
                    anchors.left: ic.right; anchors.leftMargin: 8; anchors.right: lib.left; y: 5
                    Text { textFormat: Text.PlainText; text: modelData.name; color: "white"; font.pixelSize: Theme.body; font.bold: modelData.nameMatch; elide: Text.ElideRight; width: parent.width }
                    Text { visible: !!modelData.snippet; textFormat: Text.PlainText; text: modelData.snippet || ""; color: Theme.textDim; font.pixelSize: Theme.small; elide: Text.ElideRight; width: parent.width }
                }
                Text { id: lib; anchors.right: parent.right; anchors.rightMargin: 8; y: 6; textFormat: Text.PlainText; text: modelData.library; color: Theme.textDim; font.pixelSize: Theme.tiny }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true
                            onClicked: list.currentIndex = index
                            onDoubleClicked: root.openCurrent(false) }
            }
            Text { anchors.centerIn: parent; visible: field.text.length > 0 && list.count === 0; text: qsTr("No results"); color: Theme.textDim }
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Enter: open   ·   Ctrl+Enter: add to playlist") + (App.currentPlaylist ? "" : qsTr(" (select a playlist first)"))
            color: Theme.textDim; font.pixelSize: Theme.tiny
        }
    }
}
