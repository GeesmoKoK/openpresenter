import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Qt.labs.folderlistmodel
import OpenPresenter

// Media Bin (SPEC §1.8): outline (video inputs, playlists, folders, smart playlists) + grid or list of cues + footer.
Rectangle {
    id: root
    color: "transparent"
    property real thumb: 150
    property string filter: ""
    property bool outlineOpen: true
    property bool listView: false
    property bool inputs: false                 // the Video Inputs playlist is selected
    property bool content: false                // the Content folder is shown (toolbar Content button)
    readonly property string contentDir: App.proRoot + "/Content"
    onInputsChanged: if (inputs) content = false
    // Selection: ids, so it stays on its cues when others are deleted, moved or added. anchor: the last one clicked, where a range starts
    property var picked: []
    property string anchor: ""
    readonly property var selection: shown.filter(i => picked.indexOf(i.id) >= 0)   // what the filter hides is left alone
    // Edit commands are for the bin, not for the slides: from a click in it until something else has the focus.
    // An open menu takes the focus for a moment, but its commands are still for the bin.
    property bool focused: false
    readonly property Item focusItem: Window.activeFocusItem
    onFocusItemChanged: {
        let i = focusItem
        while (i && i !== grid && i !== Overlay.overlay) i = i.parent
        if (i === grid) { focused = true; return }
        if (focusItem && !i) focused = false
    }
    readonly property string listId: MediaPlaylists.current
    onListIdChanged: picked = []
    readonly property var playlist: MediaPlaylists.playlists.find(p => p.uuid === MediaPlaylists.current) || null
    readonly property var shown: MediaPlaylists.items.filter(i => !root.filter || i.name.toLowerCase().indexOf(root.filter.toLowerCase()) >= 0)
    Settings { category: "mediaBin"; property alias thumb: root.thumb; property alias list: root.listView; property alias outline: root.outlineOpen }

    function time(s) { s = Math.round(s || 0); return Math.floor(s / 60) + ":" + ("0" + s % 60).slice(-2) }
    function poster(c) { if (MediaThumbs.revision < 0 || !c.file) return ""; return MediaThumbs.thumb(c.file) }
    function duration(c) { if (MediaThumbs.revision < 0 || !c.video || !c.file) return ""; const d = MediaThumbs.info(c.file).duration; return d > 0 ? time(d) : "" }
    function isLive(c) { return !!c.uuid && MediaEngine.current.uuid === c.uuid }
    function pick(c, modifiers) {
        const ctrl = modifiers & Qt.ControlModifier, ids = shown.map(i => i.id), a = ids.indexOf(anchor), at = ids.indexOf(c.id)
        if ((modifiers & Qt.ShiftModifier) && a >= 0) {
            const range = ids.slice(Math.min(a, at), Math.max(a, at) + 1)
            picked = ctrl ? picked.concat(range.filter(i => picked.indexOf(i) < 0)) : range
        } else if (ctrl && picked.indexOf(c.id) >= 0) {
            picked = picked.filter(i => i !== c.id)
            anchor = picked.length ? picked[picked.length - 1] : ""
        } else { picked = ctrl ? picked.concat([c.id]) : [c.id]; anchor = c.id }
    }
    function hit(c, modifiers) {
        grid.forceActiveFocus()
        const only = !(modifiers & (Qt.ControlModifier | Qt.ShiftModifier))   // with them: selects, never triggers
        pick(c, modifiers)
        if (only && !c.missing) MediaPlaylists.trigger(c.index)
    }
    // cues a command or drag that starts on this one is for: the whole selection when it is part of it
    function targets(c) { return picked.indexOf(c.id) >= 0 ? selection : [c] }
    function indexes(d) { return d.getDataAsString("application/x-openpresenter-media").split(",").map(Number) }
    function command(c) {
        const l = selection.map(i => i.index)
        if (c === "selectAll") { picked = shown.map(i => i.id); if (picked.indexOf(anchor) < 0) anchor = picked[0] || "" }
        else if (c === "deselect") picked = []
        else if (c === "delete") MediaPlaylists.removeItems(l)
        else if (c === "undo") return MediaPlaylists.undoRemove()
        else if (c === "duplicate") MediaPlaylists.duplicateItems(l)
        else return c === "cut" || c === "copy" || c === "paste"   // nothing here, but not the slides either
        return true
    }
    Connections { target: KeyMap; function onPressed(p) {   // most of the window does not take the focus by itself
        if (grid.activeFocus && p.y >= (root.Window.window.menuBar?.height ?? 0) && !grid.contains(grid.mapFromItem(null, p))) root.forceActiveFocus()
    } }
    function openList(id) {
        content = id === "content"
        inputs = id === "inputs"
        if (!content && !inputs) MediaPlaylists.current = id
    }
    function findBackgrounds() { return backgrounds }
    function inspect(list) { inspector.openBin("media", list) }
    function rename(target, name) { renameDialog.target = target; renameField.text = name; renameDialog.open(); renameField.forceActiveFocus(); renameField.selectAll() }

    SplitView {
        anchors.fill: parent
        handle: SplitBar {}

        // outline
        Rectangle {
            SplitView.preferredWidth: 180; SplitView.minimumWidth: 120
            visible: root.outlineOpen
            color: Theme.panel
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.toolbar
                    Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Media"); color: Theme.text; font.pixelSize: Theme.body; font.weight: Font.DemiBold }
                }
                ListView {
                    id: outline
                    objectName: "mediaOutline"
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    model: [{ uuid: "inputs", name: qsTr("Video Inputs"), depth: 0, count: LiveVideo.inputs.length },
                            { uuid: "content", name: qsTr("Content"), depth: 0, count: contentFiles.count }].concat(MediaPlaylists.playlists)
                    delegate: Rectangle {
                        id: prow
                        required property var modelData
                        readonly property bool isInputs: modelData.uuid === "inputs"
                        readonly property bool isContent: modelData.uuid === "content"
                        width: outline.width; height: Theme.rowHeight
                        color: isContent ? (root.content ? Theme.picked : "transparent") : root.content ? "transparent" : isInputs ? (root.inputs ? Theme.picked : "transparent") : !root.inputs && MediaPlaylists.current === modelData.uuid ? Theme.picked : "transparent"
                        Row {
                            x: 8 + prow.modelData.depth * 12; anchors.verticalCenter: parent.verticalCenter; spacing: 6
                            Icon { visible: prow.modelData.folder === true; name: "chevron"; size: 11; rotation: prow.modelData.expanded ? 0 : -90; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                            Icon { name: prow.isContent ? "content" : prow.isInputs ? "livevideo" : prow.modelData.folder || prow.modelData.smart ? "folder" : "playlist"; size: 14; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                            Text { textFormat: Text.PlainText; text: prow.modelData.name; color: Theme.text; font.pixelSize: Theme.body; elide: Text.ElideRight; width: Math.min(implicitWidth, outline.width - 70 - prow.modelData.depth * 12) }
                        }
                        Text { visible: !prow.modelData.folder; anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: prow.modelData.count; color: Theme.textDim; font.pixelSize: Theme.tiny }
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: (e) => {
                                if (prow.isContent || prow.isInputs) { root.openList(prow.modelData.uuid); return }
                                if (e.button === Qt.RightButton) { plMenu.item = prow.modelData; plMenu.popup(); return }
                                if (prow.modelData.folder) MediaPlaylists.toggleExpanded(prow.modelData.uuid)
                                else root.openList(prow.modelData.uuid)
                            }
                        }
                        DropArea {   // a cue dragged from the grid moves to this playlist; files are imported into it
                            anchors.fill: parent
                            enabled: !prow.isInputs && !prow.isContent && !prow.modelData.folder
                            onDropped: (d) => {
                                if (d.formats.indexOf("application/x-openpresenter-media") >= 0) MediaPlaylists.moveToPlaylist(root.indexes(d), prow.modelData.uuid)
                                else if (d.hasUrls) { MediaPlaylists.current = prow.modelData.uuid; root.inputs = false; MediaPlaylists.addFiles(d.urls) }
                            }
                            Rectangle { anchors.fill: parent; color: "transparent"; border.color: Theme.select; border.width: parent.containsDrag ? 2 : 0 }
                        }
                    }
                }
            }
            SheetEdge {}
        }

        Rectangle {
            color: Theme.panel
            ColumnLayout {
                id: lists
                anchors.fill: parent
                spacing: 0
                LiveVideoGrid { bottomMargin: footer.height; visible: root.inputs; Layout.fillWidth: true; Layout.fillHeight: true; thumb: root.thumb }

                // Content: media files in <workspace>/Content; click shows/plays one, double-click adds it to the current media playlist
                GridView {
                    id: contentGrid
                    objectName: "contentGrid"
                    visible: root.content && !root.inputs
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    leftMargin: 10; topMargin: 10; bottomMargin: footer.height
                    cellWidth: root.thumb + 12; cellHeight: root.thumb * 9 / 16 + 26
                    ScrollBar.vertical: ScrollBar {}
                    model: FolderListModel {
                        id: contentFiles
                        folder: "file://" + root.contentDir
                        showDirs: false
                        nameFilters: ["*.jpg", "*.jpeg", "*.png", "*.gif", "*.bmp", "*.webp", "*.tif", "*.tiff", "*.heic", "*.mp4", "*.mov", "*.m4v", "*.mkv", "*.avi", "*.webm", "*.mp3", "*.wav", "*.m4a", "*.aac", "*.flac", "*.ogg"]
                        caseSensitive: false
                    }
                    delegate: Item {
                        id: cc
                        required property string filePath
                        required property string fileName
                        width: contentGrid.cellWidth; height: contentGrid.cellHeight
                        Rectangle {
                            id: cth
                            width: root.thumb; height: root.thumb * 9 / 16; color: "black"
                            Image { anchors.fill: parent; asynchronous: true; fillMode: Image.PreserveAspectFit; sourceSize.width: 480
                                    source: { if (MediaThumbs.revision < 0) return ""; return MediaThumbs.thumb(cc.filePath) } }
                            Icon { visible: App.isAudioFile(cc.filePath); anchors.centerIn: parent; name: "audio"; size: 24; color: Theme.textDim }
                        }
                        Text { y: cth.height + 3; width: root.thumb; textFormat: Text.PlainText; text: cc.fileName; color: Theme.text; font.pixelSize: Theme.small; elide: Text.ElideMiddle; horizontalAlignment: Text.AlignHCenter }
                        TapHandler {
                            onTapped: App.isAudioFile(cc.filePath) ? App.triggerAudio(cc.filePath) : App.triggerMedia(cc.filePath)
                            onDoubleTapped: { MediaPlaylists.addFiles(["file://" + cc.filePath]); root.content = false }
                        }
                    }
                    Text {
                        anchors.centerIn: parent; visible: contentGrid.count === 0
                        width: parent.width - 40; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                        textFormat: Text.PlainText; text: qsTr("No content yet. Put images, videos and audio in %1").arg(root.contentDir)
                        color: Theme.textDisabled; font.pixelSize: Theme.body
                    }
                }

                Item {
                    visible: !root.inputs && !root.content
                    Layout.fillWidth: true; Layout.fillHeight: true
                    DropArea {
                        id: drop
                        anchors.fill: parent
                        onDropped: (d) => { if (d.hasUrls && d.formats.indexOf("application/x-openpresenter-media") < 0) MediaPlaylists.addFiles(d.urls) }
                    }
                    GridView {
                        id: grid
                        objectName: "mediaGrid"
                        anchors.fill: parent
                        clip: true
                        leftMargin: 10; topMargin: 10; bottomMargin: footer.height
                        readonly property bool rows: root.listView
                        cellWidth: rows ? width - 20 : root.thumb + 12
                        cellHeight: rows ? 40 : root.thumb * 9 / 16 + 26
                        KeepPlace { view: grid; items: root.shown; key: MediaPlaylists.current }
                        ScrollBar.vertical: ScrollBar {}
                        TapHandler { onTapped: (e) => { if (!grid.itemAt(e.position.x + grid.contentX, e.position.y + grid.contentY)) { grid.forceActiveFocus(); root.picked = [] } } }
                        delegate: Item {
                            id: cell
                            objectName: "mediaCell"
                            required property var modelData
                            readonly property bool live: root.isLive(modelData)
                            readonly property bool selected: root.picked.indexOf(modelData.id) >= 0
                            width: grid.cellWidth; height: grid.cellHeight
                            Drag.dragType: Drag.Automatic
                            Drag.active: dragger.active
                            Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
                            Drag.mimeData: ({ "application/x-openpresenter-media": root.targets(modelData).map(i => i.index).join(",") })
                            Rectangle {
                                id: th
                                width: grid.rows ? 64 : root.thumb; height: grid.rows ? 36 : root.thumb * 9 / 16
                                color: cell.modelData.missing ? Theme.control : "black"
                                border.width: cell.live ? 3 : cell.selected ? 2 : 0
                                border.color: cell.live ? Theme.live : Theme.select
                                Image {
                                    id: pic
                                    anchors.fill: parent; anchors.margins: th.border.width
                                    source: cell.modelData.missing ? "" : root.poster(cell.modelData)
                                    sourceSize.width: 480
                                    asynchronous: true
                                    fillMode: Image.PreserveAspectFit
                                }
                                Icon { visible: cell.modelData.video === true && pic.status !== Image.Ready; anchors.centerIn: parent; name: "video"; size: 24; color: Theme.textDim }
                                Text { visible: cell.modelData.missing === true; anchors.centerIn: parent; text: "?"; color: Theme.textDim; font.pixelSize: 26; font.bold: true }
                                Rectangle {
                                    visible: !grid.rows && durText.text.length > 0
                                    anchors { right: parent.right; bottom: parent.bottom; margins: 4 }
                                    width: durText.implicitWidth + 6; height: 14; color: "#B0000000"
                                    Text { id: durText; anchors.centerIn: parent; text: root.duration(cell.modelData); color: "white"; font.pixelSize: 9 }
                                }
                                Rectangle { visible: cell.selected; anchors.fill: parent; color: Theme.select; opacity: 0.25 }
                                Rectangle {   // foreground cues carry a tag
                                    visible: !grid.rows && cell.modelData.foreground === true
                                    anchors { left: parent.left; top: parent.top; margins: 4 }
                                    width: 16; height: 14; color: Theme.media
                                    Text { anchors.centerIn: parent; text: "F"; color: "white"; font.pixelSize: 9; font.bold: true }
                                }
                            }
                            Text {
                                x: grid.rows ? th.width + 10 : 0; y: grid.rows ? (36 - height) / 2 : th.height + 3
                                width: grid.rows ? parent.width - 330 : root.thumb
                                textFormat: Text.PlainText; text: cell.modelData.name; color: Theme.text; font.pixelSize: grid.rows ? Theme.body : Theme.small; elide: Text.ElideMiddle
                                horizontalAlignment: grid.rows ? Text.AlignLeft : Text.AlignHCenter
                            }
                            Row {   // list view columns
                                visible: grid.rows
                                anchors { right: parent.right; rightMargin: 12; verticalCenter: th.verticalCenter }
                                Text { width: 90; text: cell.modelData.foreground ? qsTr("Foreground") : qsTr("Background"); color: Theme.textDim; font.pixelSize: Theme.small }
                                Text { width: 90; textFormat: Text.PlainText; text: { if (MediaThumbs.revision < 0 || !cell.modelData.file) return ""; const i = MediaThumbs.info(cell.modelData.file); return i.width > 0 ? i.width + " × " + i.height : "" } color: Theme.textDim; font.pixelSize: Theme.small }
                                Text { width: 50; text: root.duration(cell.modelData); color: Theme.textDim; font.pixelSize: Theme.small; horizontalAlignment: Text.AlignRight }
                            }
                            DragHandler { id: dragger; target: null; onActiveChanged: if (active && !cell.selected) root.pick(cell.modelData, 0) }
                            TapHandler {
                                id: tap
                                acceptedButtons: Qt.LeftButton
                                onTapped: root.hit(cell.modelData, tap.point.modifiers)
                            }
                            TapHandler { acceptedButtons: Qt.RightButton; onTapped: { grid.forceActiveFocus(); if (!cell.selected) root.pick(cell.modelData, 0); cueMenu.cue = cell.modelData; cueMenu.popup() } }
                            DropArea {   // reorder
                                anchors.fill: parent
                                enabled: root.filter === ""
                                keys: []
                                onDropped: (d) => {
                                    if (d.formats.indexOf("application/x-openpresenter-media") >= 0) MediaPlaylists.moveItems(root.indexes(d), cell.modelData.index)
                                    else if (d.hasUrls) MediaPlaylists.addFiles(d.urls, cell.modelData.index)
                                }
                                Rectangle { visible: parent.containsDrag; width: 2; height: th.height; color: Theme.select }
                            }
                        }
                        Text {
                            anchors.centerIn: parent; visible: grid.count === 0
                            textFormat: Text.PlainText; text: root.filter ? qsTr("No media matches “%1”").arg(root.filter) : qsTr("Drag images and videos here")
                            color: Theme.textDisabled; font.pixelSize: Theme.body
                        }
                    }
                    Rectangle { anchors.fill: parent; color: "transparent"; border.color: Theme.select; border.width: drop.containsDrag ? 2 : 0 }
                }

            }
            GlassBar {
                id: footer
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                under: lists
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 8
                    ToolButtonPP { iconName: "playlist"; showLabel: false; implicitWidth: 28; implicitHeight: 24; active: root.outlineOpen; onClicked: root.outlineOpen = !root.outlineOpen; ToolTip.text: qsTr("Playlists") }
                    ComboBox {   // with the outline closed: which list this is, and the way to the others
                        objectName: "mediaNavigator"
                        visible: !root.outlineOpen
                        implicitWidth: 170
                        readonly property var places: [{ uuid: "inputs", name: qsTr("Video Inputs") }, { uuid: "content", name: qsTr("Content") }].concat(MediaPlaylists.allPlaylists)
                        model: places.map(p => p.name)
                        currentIndex: places.findIndex(p => p.uuid === (root.inputs ? "inputs" : root.content ? "content" : MediaPlaylists.current))
                        onActivated: (i) => root.openList(places[i].uuid)
                    }
                    ToolButtonPP {
                        objectName: "mediaAdd"
                        iconName: "plus"; showLabel: false; implicitWidth: 28; implicitHeight: 24; ToolTip.text: qsTr("Add")
                        onClicked: root.inputs ? inputDialog.edit("") : addMenu.popup()
                        Menu {
                            id: addMenu
                            MenuItem { text: qsTr("Import Media…"); onTriggered: fileDialog.open() }
                            MenuItem { text: qsTr("New Motion Background…"); onTriggered: { root.inputs = root.content = false; backgrounds.openNew() } }
                            MenuSeparator {}
                            MenuItem { text: qsTr("New Playlist"); onTriggered: { root.inputs = false; const u = MediaPlaylists.createPlaylist(""); root.rename(u, qsTr("New Playlist")) } }
                            MenuItem { text: qsTr("New Playlist Folder"); onTriggered: { const u = MediaPlaylists.createPlaylist("", "folder"); root.rename(u, qsTr("New Folder")) } }
                            MenuItem { text: qsTr("New Smart Playlist…"); onTriggered: folderDialog.open() }
                            MenuSeparator {}
                            MenuItem { text: qsTr("Add Video Input…"); onTriggered: { root.inputs = true; inputDialog.edit("") } }
                        }
                    }
                    TransitionButton { objectName: "mediaTransition"; which: "media" }
                    Text { textFormat: Text.PlainText; text: Transitions.media.name || ""; color: Theme.textDim; font.pixelSize: Theme.small }
                    Text { visible: MediaPlaylists.importing > 0; text: qsTr("Importing %1…").arg(MediaPlaylists.importing); color: Theme.live; font.pixelSize: Theme.small }
                    Item { Layout.fillWidth: true }
                    Text { objectName: "mediaSelectionCount"; visible: grid.visible && root.selection.length > 1; text: qsTr("%1 selected").arg(root.selection.length); color: Theme.textDim; font.pixelSize: Theme.small }
                    TextField { objectName: "mediaFilter"; implicitWidth: 140; implicitHeight: 22; placeholderText: qsTr("Filter"); font.pixelSize: Theme.small; color: Theme.text; background: Rectangle { color: Theme.field }
                        onTextChanged: root.filter = text }
                    ToolButtonPP { iconName: "grid"; showLabel: false; implicitWidth: 28; implicitHeight: 24; active: !root.listView; onClicked: root.listView = false; ToolTip.text: qsTr("Grid") }
                    ToolButtonPP { iconName: "list"; showLabel: false; implicitWidth: 28; implicitHeight: 24; active: root.listView; onClicked: root.listView = true; ToolTip.text: qsTr("List") }
                    Slider { implicitWidth: 100; from: 90; to: 300; value: root.thumb; enabled: !root.listView; onMoved: root.thumb = value }
                }
            }
            SheetEdge {}
        }
    }

    BackgroundsWindow { id: backgrounds }
    Menu {
        id: cueMenu
        property var cue: ({})
        readonly property bool smart: !!root.playlist && root.playlist.smart
        objectName: "mediaCueMenu"
        readonly property bool one: root.selection.length < 2
        readonly property var indexes: root.selection.map(i => i.index)
        function set(values) { MediaPlaylists.setItems(indexes, values) }
        MenuItem { text: qsTr("Inspector…"); onTriggered: root.inspect([cueMenu.cue].concat(root.selection.filter(i => i.id !== cueMenu.cue.id))) }
        Menu {
            title: qsTr("Scaling")
            Repeater {
                model: [["fit", qsTr("Scale to Fit")], ["fill", qsTr("Scale to Fill")], ["stretch", qsTr("Stretch to Fill")]]
                MenuItem { text: modelData[1]; checkable: true; checked: cueMenu.cue.scaling === modelData[0] && !cueMenu.cue.blur; onTriggered: cueMenu.set({ blur: false, scaling: modelData[0] }) }
            }
            MenuItem { text: qsTr("Scale + Blur"); checkable: true; checked: cueMenu.cue.blur === true; onTriggered: cueMenu.set({ scaling: "fit", blur: true }) }
        }
        Menu {
            title: qsTr("Layer")
            MenuItem { text: qsTr("Background"); checkable: true; checked: !cueMenu.cue.foreground; onTriggered: cueMenu.set({ foreground: false }) }
            MenuItem { text: qsTr("Foreground"); checkable: true; checked: cueMenu.cue.foreground === true; onTriggered: cueMenu.set({ foreground: true }) }
        }
        MenuItem {
            text: qsTr("Edit Background…")
            visible: cueMenu.one && !!cueMenu.cue.file && !!Backgrounds.read(cueMenu.cue.file).type; height: visible ? implicitHeight : 0
            onTriggered: backgrounds.edit(cueMenu.cue.file, cueMenu.cue.name)
        }
        MenuItem { text: qsTr("Rename…"); enabled: cueMenu.one; onTriggered: root.rename("cue:" + cueMenu.cue.id, cueMenu.cue.name) }
        Menu {
            title: qsTr("Move to Playlist")
            Repeater {
                model: MediaPlaylists.allPlaylists.filter(p => !p.smart && p.uuid !== MediaPlaylists.current)
                MenuItem { text: modelData.name; onTriggered: MediaPlaylists.moveToPlaylist(cueMenu.indexes, modelData.uuid) }
            }
        }
        MenuItem { text: qsTr("Duplicate"); enabled: !cueMenu.smart; onTriggered: root.command("duplicate") }
        MenuItem { text: qsTr("Reveal in File Manager"); enabled: cueMenu.one && !cueMenu.cue.missing; onTriggered: Qt.openUrlExternally(cueMenu.cue.url.replace(/[^/]*$/, "")) }
        MenuItem { text: qsTr("Locate File…"); visible: cueMenu.one && cueMenu.cue.missing === true; height: visible ? implicitHeight : 0; onTriggered: { relinkDialog.item = cueMenu.cue.id; relinkDialog.open() } }
        MenuSeparator {}
        MenuItem { text: qsTr("Delete"); enabled: !cueMenu.smart; onTriggered: root.command("delete") }
    }
    Menu {
        id: plMenu
        property var item: ({})
        MenuItem { text: qsTr("Rename…"); onTriggered: root.rename(plMenu.item.uuid, plMenu.item.name) }
        MenuItem { text: qsTr("New Playlist in Folder"); enabled: plMenu.item.folder === true; onTriggered: MediaPlaylists.createPlaylist("", "playlist", plMenu.item.uuid) }
        Menu {
            title: qsTr("Move to")
            MenuItem { text: qsTr("Top Level"); onTriggered: MediaPlaylists.movePlaylist(plMenu.item.uuid, "") }
            Repeater { model: MediaPlaylists.playlists.filter(p => p.folder && p.uuid !== plMenu.item.uuid)
                       MenuItem { text: modelData.name; onTriggered: MediaPlaylists.movePlaylist(plMenu.item.uuid, modelData.uuid) } }
        }
        MenuSeparator {}
        MenuItem { text: qsTr("Delete"); onTriggered: deleteDialog.open() }
    }

    Dialog {
        id: deleteDialog
        title: qsTr("Delete “%1”?").arg(Theme.plain(plMenu.item.name || ""))
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Yes | Dialog.Cancel
        Text { text: qsTr("The media files stay on disk."); color: Theme.text }
        onAccepted: MediaPlaylists.deletePlaylist(plMenu.item.uuid)
    }
    Dialog {
        id: renameDialog
        property string target
        title: qsTr("Rename")
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: renameField; width: 240; color: Theme.text; selectByMouse: true; onAccepted: renameDialog.accept() }
        onAccepted: target.startsWith("cue:") ? root.setById(target.slice(4), "name", renameField.text) : MediaPlaylists.renamePlaylist(target, renameField.text)
    }
    function setById(id, k, v) { const c = MediaPlaylists.items.find(i => i.id === id); if (c) MediaPlaylists.setItem(c.index, k, v) }   // the list may have changed since the dialog opened
    readonly property var kinds: [qsTr("Media files (*.jpg *.jpeg *.png *.gif *.bmp *.webp *.tif *.tiff *.svg *.mp4 *.mov *.m4v *.avi *.mkv *.webm *.mpg *.mpeg *.wmv *.mts *.m2ts)")]
    FileDialog { id: fileDialog; title: qsTr("Import Media"); fileMode: FileDialog.OpenFiles; nameFilters: root.kinds; onAccepted: MediaPlaylists.addFiles(selectedFiles) }
    FileDialog { id: relinkDialog; property string item; title: qsTr("Locate File"); nameFilters: root.kinds; onAccepted: root.setById(item, "file", selectedFile.toString()) }
    FolderDialog { id: folderDialog; title: qsTr("Folder for the Smart Playlist"); onAccepted: { root.inputs = false; MediaPlaylists.createPlaylist("", "smart", "", selectedFolder) } }

    LiveVideoInputDialog { id: inputDialog }
    MediaInspector { id: inspector }
    Connections { target: Screens; function onWindowRequested(name) {
        const a = name.split(":")
        if (name.startsWith("mediaInspector:bin:")) { root.inspect(MediaPlaylists.items.filter(i => i.index === Number(a[2]))); inspector.tab = Number(a[3] || 0) }
        else if (name.startsWith("mediaInspector:audio:")) { inspector.openBin("audio", AudioPlaylists.tracks.filter(i => i.index === Number(a[2]))); inspector.tab = Number(a[3] || 0) }
        else if (name.startsWith("mediaInspector:")) inspector.open(App.selectedPath, Number(name.slice(15))) } }
}
