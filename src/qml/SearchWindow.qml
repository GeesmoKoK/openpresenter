import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Quick Search (Ctrl+F, SPEC §1.3): presentation names and slide text across all libraries.
// Enter opens the selection, Ctrl+Enter adds it to the selected playlist. Results can be dragged into a playlist, so
// the main window stays in use: a click there takes the keys, a click here takes them back.
Popup {
    id: root
    parent: Overlay.overlay
    x: Math.round((parent.width - width) / 2); y: 100
    width: 560; height: 440
    margins: 0   // stays inside the window
    modal: false; focus: true
    closePolicy: Popup.NoAutoClose   // CloseOnEscape would also turn off the shortcuts of the main window
    padding: 0
    property var results: []
    background: Rectangle { color: Theme.panelAlt; border.color: Theme.controlHover }
    onOpened: takeKeys()
    function open() { if (visible) takeKeys(); else visible = true }   // Ctrl+F also brings the keys back
    function takeKeys() { field.selectAll(); field.forceActiveFocus() }
    Timer { id: debounce; interval: 150; onTriggered: root.find() }
    function find() { root.results = QuickSearch.search(field.text); list.currentIndex = 0 }

    function openCurrent(add) {
        if (debounce.running) { debounce.stop(); find() }   // Return right after typing: what the words say now
        const r = results[list.currentIndex]
        if (!r) return
        if (add) { if (App.currentPlaylist) App.addToPlaylist(r.path, App.selectedItem >= 0 ? App.selectedItem + 1 : -1) }
        else App.selectedPath = r.path
        if (!add) root.close()
    }

    Connections {   // a click in the main window: Space, Enter and arrows run the show again
        target: KeyMap
        function onPressed(p) { if (root.visible && !rowMenu.visible && !root.contentItem.contains(root.contentItem.mapFromItem(null, p))) field.focus = false }
    }
    // an Escape in the slide editor first deselects its objects
    Shortcut { sequence: "Escape"; enabled: root.visible && (win.typing || win.mode === "show" || !EditorOps.selection.length); onActivated: root.close() }
    DropArea { anchors.fill: parent; keys: ["doc"] }   // a result let go over the search does not reach what is below
    // drag payload, as in LibraryPanel
    Rectangle {
        id: ghost
        property string kind: "doc"
        property string payload
        property alias label: ghostLabel.text
        parent: root.visible ? root.parent : null   // an overlay with a child is shown and takes the clicks of the window
        z: 1000
        visible: Drag.active
        width: ghostLabel.implicitWidth + 20; height: 22;
        color: Theme.select; opacity: 0.9
        Drag.keys: [kind]
        Drag.hotSpot.x: 8; Drag.hotSpot.y: 11
        Text { id: ghostLabel; anchors.centerIn: parent; textFormat: Text.PlainText; color: Theme.selectInk; font.pixelSize: Theme.small }
    }
    Menu {
        id: rowMenu
        property string path; property string name
        MenuItem { text: qsTr("Open"); onTriggered: root.openCurrent(false) }
        Menu {
            title: qsTr("Add to Playlist")
            enabled: playlists.count > 0
            Repeater {
                id: playlists
                model: App.playlists.filter(p => !p.folder)
                MenuItem { text: modelData.name; onTriggered: App.addToPlaylist(rowMenu.path, -1, modelData.uuid) }
            }
        }
        MenuSeparator {}
        MenuItem { text: qsTr("Rename"); onTriggered: library.rename(qsTr("Rename Presentation"), rowMenu.name, t => { App.renamePresentation(rowMenu.path, t); debounce.restart() }) }
        MenuItem { text: qsTr("Duplicate"); onTriggered: { App.duplicatePresentation(rowMenu.path); debounce.restart() } }
        MenuItem { text: qsTr("Reveal in Library"); onTriggered: { win.setMode("show"); library.reveal(rowMenu.path) } }
        MenuItem { text: qsTr("Reveal in File Manager"); onTriggered: LibraryOps.reveal(rowMenu.path) }
        MenuSeparator {}
        Menu {
            title: qsTr("Export")
            MenuItem { text: qsTr("Presentation…"); onTriggered: porter.exportPresentation(rowMenu.path) }
            MenuItem { text: qsTr("Bundle…"); onTriggered: porter.exportBundle(rowMenu.path) }
            MenuItem { text: qsTr("Text…"); onTriggered: porter.exportText(rowMenu.path) }
        }
    }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10
        spacing: 8
        Item {   // title: moves the search off what it covers
            Layout.fillWidth: true; Layout.preferredHeight: 20
            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Search"); color: Theme.textDim; font.pixelSize: Theme.small; font.weight: Font.DemiBold }
            MouseArea {
                anchors.fill: parent
                property point from
                onPressed: (m) => { from = Qt.point(m.x, m.y); field.forceActiveFocus() }
                onPositionChanged: (m) => { root.x = Math.max(0, Math.min(root.parent.width - root.width, root.x + m.x - from.x)); root.y = Math.max(0, Math.min(root.parent.height - root.height, root.y + m.y - from.y)) }
            }
            ToolButtonPP { objectName: "quickSearchClose"; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; iconName: "x"; showLabel: false; implicitWidth: 22; implicitHeight: 20; ToolTip.text: qsTr("Close (Esc)"); onClicked: root.close() }
        }
        RowLayout {
            Icon { name: "search"; size: 18; color: Theme.textDim }
            TextField {
                id: field
                objectName: "quickSearchField"
                Layout.fillWidth: true
                placeholderText: qsTr("Search presentations and lyrics")
                color: Theme.text; font.pixelSize: 15
                background: Rectangle { color: Theme.control }
                onTextChanged: debounce.restart()
                Keys.onUpPressed: list.decrementCurrentIndex()
                Keys.onDownPressed: list.incrementCurrentIndex()
                // Ctrl+D, Alt+Right... are for the slides behind; clear (F1...) and Ctrl+F still work
                Keys.onShortcutOverride: (e) => e.accepted = (e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) !== 0 && !(e.key === Qt.Key_F && e.modifiers === Qt.ControlModifier)
                Keys.onTabPressed: {}       // the keys stay here: in the main window they run the show
                Keys.onBacktabPressed: {}
                Keys.onReturnPressed: (e) => root.openCurrent(e.modifiers & Qt.ControlModifier)
                Keys.onEnterPressed: (e) => root.openCurrent(e.modifiers & Qt.ControlModifier)
            }
        }
        ListView {
            id: list
            objectName: "quickSearchList"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            model: root.results
            highlightMoveDuration: 0
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                width: list.width; height: col.implicitHeight + 10
                color: ListView.isCurrentItem ? Theme.picked : ma.containsMouse ? Theme.control : "transparent"
                Icon { id: ic; name: "doc"; size: 14; x: 8; y: 7; color: parent.ListView.isCurrentItem ? "white" : Theme.textDim }
                Column {
                    id: col
                    anchors.left: ic.right; anchors.leftMargin: 8; anchors.right: lib.left; y: 5
                    Text { textFormat: Text.PlainText; text: modelData.name; color: "white"; font.pixelSize: Theme.body; font.bold: modelData.nameMatch; elide: Text.ElideRight; width: parent.width }
                    Text { visible: !!modelData.snippet; textFormat: Text.PlainText; text: modelData.snippet || ""; color: Theme.textDim; font.pixelSize: Theme.small; elide: Text.ElideRight; width: parent.width }
                }
                Text { id: lib; anchors.right: parent.right; anchors.rightMargin: 8; y: 6; textFormat: Text.PlainText; text: modelData.library; color: Theme.textDim; font.pixelSize: Theme.tiny }
                MouseArea {
                    id: ma
                    anchors.fill: parent; hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    drag.target: ghost; drag.smoothed: false   // stays under the mouse: it is what chooses the row
                    preventStealing: true   // else the list flicks when the mouse goes up or down first
                    onPressed: (m) => {
                        list.currentIndex = index
                        field.forceActiveFocus()
                        const p = mapToItem(root.parent, m.x, m.y)
                        ghost.x = p.x - 8; ghost.y = p.y - 11; ghost.payload = modelData.path; ghost.label = modelData.name
                    }
                    onPositionChanged: if (drag.active && !ghost.Drag.active) ghost.Drag.active = true
                    onReleased: if (ghost.Drag.active) { ghost.Drag.drop(); ghost.Drag.active = false }
                    onCanceled: ghost.Drag.cancel()
                    onClicked: (m) => { if (m.button !== Qt.RightButton) return; rowMenu.path = modelData.path; rowMenu.name = modelData.name; rowMenu.popup() }
                    onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) root.openCurrent(false) }
                }
            }
            Text { anchors.centerIn: parent; visible: field.text.length > 0 && list.count === 0; text: qsTr("No results"); color: Theme.textDim }
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Enter: open   ·   Ctrl+Enter: add to playlist") + (App.currentPlaylist ? "" : qsTr(" (select a playlist first)")) + qsTr("   ·   or drag into a playlist")
            color: Theme.textDim; font.pixelSize: Theme.tiny
        }
    }
}
