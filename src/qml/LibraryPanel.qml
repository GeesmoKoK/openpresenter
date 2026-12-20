import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Ambon

// Library & Playlist sidebar: outline (libraries, playlists) above, detail list below (SPEC §1.3).
Rectangle {
    id: root
    color: Theme.panel
    property string selection: "library:" + App.currentLibrary   // "library:<name>" | "playlist:<uuid>"
    readonly property bool playlistMode: selection.startsWith("playlist:")
    property string filter: ""

    component SectionHeader: Rectangle {
        property alias text: t.text
        height: 24; color: "transparent"
        Text { id: t; x: 10; anchors.verticalCenter: parent.verticalCenter; color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.small; font.weight: Font.DemiBold; font.letterSpacing: 0.3 }
    }
    component Row22: Rectangle {
        property bool selected: false
        property alias text: rt.text
        property string iconName: "doc"
        property int indent: 0
        property color iconColor: Theme.textDim
        signal clicked(var mouse)
        signal doubleClicked()
        height: Theme.rowHeight
        color: selected ? Theme.select : ma.containsMouse ? Theme.panelAlt : "transparent"
        Icon { id: ic; name: parent.iconName; size: 14; color: parent.selected ? "white" : parent.iconColor; x: 10 + parent.indent * 14; anchors.verticalCenter: parent.verticalCenter }
        Text { id: rt; anchors.left: ic.right; anchors.leftMargin: 6; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
               color: parent.selected ? "white" : Theme.text; font.family: Theme.font; font.pixelSize: Theme.body; elide: Text.ElideRight }
        MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (m) => parent.clicked(m); onDoubleClicked: parent.doubleClicked() }
    }

    SplitView {
        anchors.fill: parent
        orientation: Qt.Vertical
        handle: Rectangle { implicitHeight: 1; color: Theme.separator }

        // ---------------- outline
        Item {
            SplitView.preferredHeight: parent.height * 0.42
            SplitView.minimumHeight: 80
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.toolbar
                    Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Library"); color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.body; font.weight: Font.DemiBold }
                    ToolButtonPP { objectName: "libraryPlus"; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; iconName: "plus"; showLabel: false; implicitWidth: 26; implicitHeight: 24; onClicked: plusMenu.popup() }
                }
                ListView {
                    id: outline
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    ScrollBar.vertical: ScrollBar {}
                    model: [{ section: qsTr("LIBRARIES") }].concat(App.libraries.map(l => ({ kind: "library", name: l })))
                           .concat([{ section: qsTr("PLAYLISTS") }]).concat(App.playlists.map(p => Object.assign({ kind: "playlist" }, p)))
                    delegate: Loader {
                        width: outline.width
                        sourceComponent: modelData.section ? sec : row
                        Component { id: sec; SectionHeader { text: modelData.section } }
                        Component {
                            id: row
                            Row22 {
                                text: modelData.name
                                indent: modelData.depth || 0
                                iconName: modelData.kind === "library" ? "library" : modelData.folder ? "folder" : "playlist"
                                selected: root.selection === modelData.kind + ":" + (modelData.kind === "library" ? modelData.name : modelData.uuid)
                                onClicked: (m) => {
                                    if (modelData.kind === "library") { App.currentLibrary = modelData.name; root.selection = "library:" + modelData.name }
                                    else if (!modelData.folder) { App.currentPlaylist = modelData.uuid; root.selection = "playlist:" + modelData.uuid }
                                    if (m.button === Qt.RightButton && modelData.kind === "playlist") { playlistMenu.uuid = modelData.uuid; playlistMenu.name = modelData.name; playlistMenu.popup() }
                                }
                                onDoubleClicked: if (modelData.kind === "playlist") { renameDialog.uuid = modelData.uuid; renameField.text = modelData.name; renameDialog.open() }
                            }
                        }
                    }
                }
            }
        }

        // ---------------- detail
        Item {
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                ListView {
                    id: detail
                    objectName: "detailList"
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    ScrollBar.vertical: ScrollBar {}
                    model: root.playlistMode ? App.playlistItems
                                             : App.documents.filter(d => !root.filter || d.name.toLowerCase().indexOf(root.filter.toLowerCase()) >= 0)
                    delegate: Loader {
                        width: detail.width
                        sourceComponent: modelData.kind === "header" ? headerRow : itemRow
                        Component {
                            id: headerRow
                            Rectangle {
                                height: Theme.rowHeight
                                color: modelData.color
                                Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: modelData.name; font.bold: true; color: "white"; font.pixelSize: Theme.body }
                                MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: { itemMenu.index = index; itemMenu.path = ""; itemMenu.popup() } }
                            }
                        }
                        Component {
                            id: itemRow
                            Row22 {
                                text: modelData.name + (modelData.arrangementName ? "  —  " + modelData.arrangementName : "")
                                iconName: modelData.kind === "placeholder" ? "placeholder" : modelData.missing ? "warning" : "doc"
                                iconColor: modelData.missing ? Theme.warn : (App.livePath && App.livePath === modelData.path ? Theme.live : Theme.textDim)
                                selected: root.playlistMode ? App.selectedItem === index : App.selectedPath === modelData.path
                                onClicked: (m) => {
                                    if (root.playlistMode) App.selectedItem = index
                                    else App.selectedPath = modelData.path
                                    if (m.button === Qt.RightButton) { itemMenu.index = index; itemMenu.path = modelData.path || ""; itemMenu.popup() }
                                }
                            }
                        }
                    }
                    DropArea {
                        anchors.fill: parent
                        onDropped: (drop) => {
                            if (!drop.hasUrls) return
                            for (const u of drop.urls) {
                                const s = u.toString()
                                if (s.toLowerCase().endsWith(".pro")) {
                                    const p = App.importFile(s)
                                    if (p && root.playlistMode) App.addToPlaylist(p)
                                }
                            }
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: Theme.footerHeight; color: Theme.toolbar
                    RowLayout {
                        anchors.fill: parent; anchors.margins: 3
                        ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 26; implicitHeight: 24; onClicked: root.playlistMode ? playlistPlus.popup() : newPresDialog.open() }
                        TextField {
                            Layout.fillWidth: true; implicitHeight: 22
                            placeholderText: qsTr("Filter")
                            font.pixelSize: Theme.small
                            color: Theme.text
                            background: Rectangle { radius: 4; color: Theme.control }
                            onTextChanged: root.filter = text
                        }
                    }
                }
            }
        }
    }

    Menu {
        id: plusMenu
        MenuItem { text: qsTr("New Presentation…"); onTriggered: newPresDialog.open() }
        MenuItem { text: qsTr("New Library"); onTriggered: newLibDialog.open() }
        MenuItem { text: qsTr("New Playlist"); onTriggered: { const u = App.createPlaylist(qsTr("Untitled Playlist")); App.currentPlaylist = u; root.selection = "playlist:" + u } }
        MenuItem { text: qsTr("New Playlist Folder"); onTriggered: App.createPlaylist(qsTr("New Folder"), true) }
        MenuSeparator {}
        MenuItem { text: qsTr("Import…"); onTriggered: importDialog.open() }
    }
    Menu {
        id: playlistPlus
        MenuItem { text: qsTr("New Header"); onTriggered: App.addHeader(qsTr("Header"), "#5164E1") }
        MenuItem { text: qsTr("New Placeholder"); onTriggered: App.addPlaceholder(qsTr("Placeholder")) }
        MenuItem { text: qsTr("Add Presentation…"); onTriggered: importDialog.open() }
    }
    Menu {
        id: playlistMenu
        property string uuid; property string name
        MenuItem { text: qsTr("Rename"); onTriggered: { renameDialog.uuid = playlistMenu.uuid; renameField.text = playlistMenu.name; renameDialog.open() } }
        MenuItem { text: qsTr("Delete"); onTriggered: App.deletePlaylist(playlistMenu.uuid) }
    }
    Menu {
        id: itemMenu
        property int index: -1
        property string path
        Menu {
            title: qsTr("Add to")
            enabled: itemMenu.path.length > 0
            Repeater {
                model: App.playlists.filter(p => !p.folder)
                MenuItem { text: modelData.name; onTriggered: App.addToPlaylist(itemMenu.path, -1, modelData.uuid) }
            }
        }
        MenuItem { text: qsTr("Duplicate"); enabled: !root.playlistMode && itemMenu.path.length > 0; onTriggered: App.duplicatePresentation(itemMenu.path) }
        MenuItem { text: root.playlistMode ? qsTr("Remove from Playlist") : qsTr("Delete")
                   onTriggered: root.playlistMode ? App.removePlaylistItem(itemMenu.index) : App.deletePresentation(itemMenu.path) }
    }

    Dialog {
        id: newPresDialog
        title: qsTr("New Presentation")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: presName; width: 260; placeholderText: qsTr("Name") }
        onOpened: { presName.text = ""; presName.forceActiveFocus() }
        onAccepted: {
            const p = App.newPresentation(presName.text)
            if (!p) return
            if (root.playlistMode) App.addToPlaylist(p)
            App.selectedPath = p
        }
    }
    Dialog {
        id: newLibDialog
        title: qsTr("New Library")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: libName; width: 260; placeholderText: qsTr("Name") }
        onAccepted: if (libName.text) { App.createLibrary(libName.text); App.currentLibrary = libName.text }
    }
    Dialog {
        id: renameDialog
        property string uuid
        title: qsTr("Rename Playlist")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: renameField; width: 260 }
        onAccepted: App.renamePlaylist(uuid, renameField.text)
    }
    FileDialog {
        id: importDialog
        title: qsTr("Import")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("ProPresenter files (*.pro *.proPlaylist)"), qsTr("All files (*)")]
        onAccepted: {
            for (const f of selectedFiles) {
                const s = f.toString()
                if (s.toLowerCase().endsWith(".proplaylist")) { App.importPlaylistFile(s); continue }
                const p = App.importFile(s)
                if (p && root.playlistMode) App.addToPlaylist(p)
            }
        }
    }
}
