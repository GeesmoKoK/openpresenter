import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import OpenPresenter

// Library & Playlist sidebar: outline (libraries, playlist tree) above, detail list below (SPEC §1.3).
Rectangle {
    id: root
    color: Theme.panel
    property string selection: "library:" + App.currentLibrary   // "library:<name>" | "playlist:<uuid>"
    readonly property bool playlistMode: selection.startsWith("playlist:")
    property string filter: ""
    property var collapsed: ({})
    property string sortKey: "name"
    property bool sortDesc: false
    property var columns: Prefs.value("library/columns", ["name"])
    readonly property var columnDefs: [
        { key: "name", title: qsTr("Name") }, { key: "category", title: qsTr("Category") },
        { key: "lastUsed", title: qsTr("Last Used") }, { key: "modified", title: qsTr("Modified") },
        { key: "arrangement", title: qsTr("Arrangement") }]
    readonly property var scheduled: CalendarSchedule.starts   // the calendar will start these
    readonly property var folders: App.playlists.filter(p => p.folder)

    // follow playlists created, chosen or deleted elsewhere (menu bar, import)
    readonly property string appPlaylist: App.currentPlaylist
    onAppPlaylistChanged: selection = appPlaylist ? "playlist:" + appPlaylist : "library:" + App.currentLibrary
    function selectPlaylist(uuid) { App.currentPlaylist = uuid; selection = "playlist:" + uuid }
    // media files or a Media Bin cue dropped on a playlist become media items; false: something else
    function dropMedia(d, index, playlist) {
        const bin = d.formats.indexOf("application/x-openpresenter-media") >= 0
        const media = bin ? d.getDataAsString("application/x-openpresenter-media").split(",").map(Number)
                          : d.hasUrls ? d.urls.map(String).filter(u => App.isMediaFile(u)) : []
        if (!media.length) return bin
        if (playlist || root.playlistMode) App.addMediaToPlaylist(media, index, playlist || "")
        return bin || media.length === d.urls.length
    }
    // before the item it is dropped on; a placeholder is filled: a song or media takes its place
    function dropOnItem(d, index) {
        const items = App.playlistItems, slot = items[index].kind === "placeholder" ? items[index].uuid : "", src = d.source
        if (!dropMedia(d, index)) {
            if (!src && d.hasUrls) porter.bring(d.urls.map(String).filter(u => !App.isMediaFile(u)), true, index, slot)
            if (!src || src.kind === "item" && src.payload === index) return
            const kind = src.kind === "item" ? items[src.payload].kind : ""
            if (src.kind === "item") App.movePlaylistItem(src.payload, src.payload < index ? index - 1 : index)
            else App.addToPlaylist(src.payload, index)
            if (kind === "header" || kind === "placeholder") return
        } else if (App.playlistItems.length === items.length) return   // nothing that could be used
        if (slot) App.removePlaylistItem(App.playlistItems.findIndex(i => i.uuid === slot))
    }
    function reveal(path) {   // Presentation > Reveal in Library
        const lib = path.split("/").slice(-2, -1)[0]
        if (App.libraries.indexOf(lib) < 0) return
        App.currentLibrary = lib; selection = "library:" + lib; App.selectedPath = path
        Qt.callLater(() => detail.positionViewAtIndex(libraryModel.findIndex(d => d.path === path), ListView.Contain))
    }
    // Up/Down in Show mode (SPEC §5.1): select the next/previous playlist item or library presentation, without triggering it
    function stepItem(d) {
        const items = root.playlistMode ? App.playlistItems : root.libraryModel
        let i = root.playlistMode ? App.selectedItem : items.findIndex(x => x.path === App.selectedPath)
        if (i < 0) i = d > 0 ? -1 : items.length
        for (let j = i + d; j >= 0 && j < items.length; j += d) {
            if (items[j].kind === "header") continue
            if (root.playlistMode) App.selectedItem = j; else App.selectedPath = items[j].path
            detail.positionViewAtIndex(j, ListView.Contain)
            return j
        }
        return i
    }
    // always a name first: typed with no field to take it, its spaces would step the show
    function askNew(what, folder = "") {
        if (what === "presentation") newPresDialog.open()
        else if (what === "header") root.rename(qsTr("New Header"), qsTr("Header"), t => App.addHeader(t, "#5164E1", App.selectedItem >= 0 ? App.selectedItem + 1 : -1))
        else if (what === "library") root.rename(qsTr("New Library"), "", t => { const n = App.createLibrary(t); if (n) { App.currentLibrary = n; root.selection = "library:" + n } })
        else if (what === "folder") root.rename(qsTr("New Playlist Folder"), qsTr("New Folder"), t => App.createPlaylist(t, true, folder))
        else root.rename(qsTr("New Playlist"), qsTr("Untitled Playlist"), t => root.selectPlaylist(App.createPlaylist(t, false, folder)))
    }
    function rename(title, text, fn) { renameDialog.title = title; renameField.text = text; renameDialog.apply = fn; renameDialog.open() }
    // There is no way back from it: ask first, unless nothing would be lost
    function deletePlaylist(uuid) {
        const i = App.playlists.findIndex(p => p.uuid === uuid)
        if (i < 0) return
        const p = App.playlists[i]
        let lists = 0, items = p.count
        for (let j = i + 1; j < App.playlists.length && App.playlists[j].depth > p.depth; ++j) { items += App.playlists[j].count; if (!App.playlists[j].folder) ++lists }
        if (!lists && !items) { App.deletePlaylist(uuid); return }
        deleteList.uuid = uuid
        deleteList.text = p.folder ? qsTr("Delete the folder “%3”? Playlists: %1, items: %2.").arg(lists).arg(items).arg(p.name) : qsTr("Delete the playlist “%2”? Items: %1.").arg(items).arg(p.name)
        deleteList.open()
    }
    function fail(text) { errorText.text = text; errorDialog.open() }
    function fmtDate(d) { return d ? Qt.formatDate(d, Locale.ShortFormat) : "" }
    function cell(doc, key) {
        if (key === "modified") return fmtDate(doc.modified)
        const info = LibraryOps.docInfo(doc.path)
        return key === "lastUsed" ? fmtDate(info.lastUsed) : (info[key] || "")
    }
    function toggleColumn(key) {
        const c = columns.slice()
        const i = c.indexOf(key)
        if (i >= 0) c.splice(i, 1); else c.push(key)
        columns = c
        Prefs.setValue("library/columns", c)
    }

    // the outline can be folded away; a drop-down over the list then changes the library or playlist (SPEC §1.1)
    property bool outlineCollapsed: Prefs.value("show/outlineCollapsed", false)
    onOutlineCollapsedChanged: Prefs.setValue("show/outlineCollapsed", outlineCollapsed)
    readonly property var outlineModel: {
        const out = [{ section: qsTr("Libraries") }]
        for (const l of App.libraries) out.push({ kind: "library", name: l })
        out.push({ section: qsTr("Playlists") })
        let hide = -1
        for (const p of App.playlists) {
            if (hide >= 0 && p.depth > hide) continue
            hide = -1
            out.push(Object.assign({ kind: "playlist" }, p))
            if (p.folder && root.collapsed[p.uuid]) hide = p.depth
        }
        return out
    }
    readonly property var libraryModel: {
        const f = root.filter.toLowerCase()
        const docs = App.documents.filter(d => !f || d.name.toLowerCase().indexOf(f) >= 0)
        if (root.sortKey !== "name") {
            const k = root.sortKey
            docs.sort((a, b) => String(root.cell(a, k)).localeCompare(String(root.cell(b, k))))
        }
        if (root.sortDesc) docs.reverse()
        return docs
    }

    component SectionHeader: Rectangle {
        property alias text: t.text
        height: 24; color: "transparent"
        Text { id: t; x: 10; anchors.verticalCenter: parent.verticalCenter; color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.small; font.weight: Font.DemiBold; font.letterSpacing: 0.3 }
    }

    // drag payload carrier (presentations from the library/search, playlist items, playlists)
    Rectangle {
        id: dragProxy
        property string kind     // "doc" | "item" | "playlist"
        property var payload
        property alias label: dragLabel.text
        z: 100
        visible: Drag.active
        width: dragLabel.implicitWidth + 20; height: 22;
        color: Theme.select; opacity: 0.9
        Drag.keys: [kind]
        Drag.hotSpot.x: 8; Drag.hotSpot.y: 11
        Text { id: dragLabel; anchors.centerIn: parent; color: Theme.selectInk; font.pixelSize: Theme.small }
    }
    // MouseArea helper: drag.target = dragProxy, call start() on press and finish() on release
    function dragStart(area, mouse, kind, payload, label) {
        const p = area.mapToItem(root, mouse.x, mouse.y)
        dragProxy.x = p.x - 8; dragProxy.y = p.y - 11
        dragProxy.kind = kind; dragProxy.payload = payload; dragProxy.label = label
    }
    function dragMove(area) { if (area.drag.active && !dragProxy.Drag.active) dragProxy.Drag.active = true }
    function dragFinish() { if (dragProxy.Drag.active) { dragProxy.Drag.drop(); dragProxy.Drag.active = false } }

    SplitView {
        anchors.fill: parent
        orientation: Qt.Vertical
        handle: Rectangle { implicitHeight: 1; color: Theme.separator }

        // ---------------- outline
        Item {
            visible: !root.outlineCollapsed
            SplitView.preferredHeight: parent.height * 0.42
            SplitView.minimumHeight: 80
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.toolbar
                    Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Library"); color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.body; font.weight: Font.DemiBold }
                    ToolButtonPP { objectName: "outlineFold"; anchors.right: parent.right; anchors.rightMargin: 28; anchors.verticalCenter: parent.verticalCenter; iconName: "chevron"; rotation: 180; showLabel: false; implicitWidth: 26; implicitHeight: 24
                                   ToolTip.text: qsTr("Collapse"); onClicked: root.outlineCollapsed = true }
                    ToolButtonPP { objectName: "libraryPlus"; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; iconName: "plus"; showLabel: false; implicitWidth: 26; implicitHeight: 24; onClicked: plusMenu.popup() }
                }
                ListView {
                    id: outline
                    objectName: "outlineList"
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    ScrollBar.vertical: ScrollBar {}
                    model: root.outlineModel
                    delegate: Loader {
                        width: outline.width
                        sourceComponent: modelData.section ? sec : row
                        Component { id: sec; SectionHeader { text: modelData.section } }
                        Component {
                            id: row
                            Rectangle {
                                id: orow
                                readonly property bool isLib: modelData.kind === "library"
                                readonly property bool sel: root.selection === modelData.kind + ":" + (isLib ? modelData.name : modelData.uuid)
                                height: Theme.rowHeight
                                color: drop.containsDrag && !drop.side ? Theme.controlHover : sel ? Theme.picked : oma.containsMouse ? Theme.panelAlt : "transparent"
                                Icon {
                                    id: disc
                                    visible: !!modelData.folder
                                    name: "chevron"; size: 12; color: Theme.textDim
                                    x: 2 + (modelData.depth || 0) * 14; anchors.verticalCenter: parent.verticalCenter
                                    rotation: root.collapsed[modelData.uuid] ? -90 : 0
                                }
                                Icon {
                                    id: oic
                                    name: orow.isLib ? "library" : modelData.folder ? "folder" : "playlist"
                                    size: 14; color: orow.sel ? "white" : Theme.textDim
                                    x: 16 + (modelData.depth || 0) * 14; anchors.verticalCenter: parent.verticalCenter
                                }
                                Text {
                                    anchors.left: oic.right; anchors.leftMargin: 6; anchors.right: osched.left; anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.name; textFormat: Text.PlainText; elide: Text.ElideRight
                                    color: orow.sel ? "white" : Theme.text; font.family: Theme.font; font.pixelSize: Theme.body
                                }
                                Icon {
                                    id: osched
                                    objectName: "scheduledIcon"
                                    visible: modelData.kind === "playlist" && root.scheduled.indexOf(modelData.uuid) >= 0
                                    name: "calendar"; size: 13; width: visible ? 17 : 0; color: orow.sel ? "white" : Theme.text
                                    anchors.right: cnt.left; anchors.verticalCenter: parent.verticalCenter
                                }
                                Text {
                                    id: cnt
                                    anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
                                    visible: modelData.kind === "playlist" && !modelData.folder
                                    text: modelData.count || ""; color: orow.sel ? "white" : Theme.textDim; font.pixelSize: Theme.tiny
                                }
                                MouseArea {
                                    id: oma
                                    anchors.fill: parent; hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    drag.target: orow.isLib ? null : dragProxy; drag.smoothed: false   // stays under the mouse: it is what is dropped
                                    onPressed: (m) => { if (!orow.isLib) root.dragStart(oma, m, "playlist", modelData.uuid, modelData.name) }
                                    onPositionChanged: root.dragMove(oma)
                                    onReleased: root.dragFinish()
                                    onClicked: (m) => {
                                        if (modelData.folder && (m.x < 30 + modelData.depth * 14 || m.button === Qt.LeftButton)) {
                                            const c = Object.assign({}, root.collapsed); c[modelData.uuid] = !c[modelData.uuid]; root.collapsed = c
                                        }
                                        if (orow.isLib) { App.currentLibrary = modelData.name; root.selection = "library:" + modelData.name }
                                        else if (!modelData.folder) root.selectPlaylist(modelData.uuid)
                                        if (m.button !== Qt.RightButton) return
                                        if (orow.isLib) { libraryMenu.name = modelData.name; libraryMenu.popup() }
                                        else { playlistMenu.uuid = modelData.uuid; playlistMenu.name = modelData.name; playlistMenu.folder = !!modelData.folder; playlistMenu.popup() }
                                    }
                                    onDoubleClicked: if (!orow.isLib) root.rename(qsTr("Rename Playlist"), modelData.name, t => App.renamePlaylist(modelData.uuid, t))
                                }
                                DropArea {
                                    id: drop
                                    anchors.fill: parent
                                    enabled: !orow.isLib
                                    objectName: "outlineDrop"
                                    keys: modelData.folder ? ["playlist"] : ["doc", "item", "playlist", "text/uri-list", "application/x-openpresenter-media"]
                                    // a playlist or folder goes before or after this one; on the middle of a folder, into it
                                    readonly property bool sorts: containsDrag && drag.source && drag.source.kind === "playlist"
                                    readonly property int side: !sorts ? 0 : modelData.folder ? (drag.y < height / 4 ? -1 : drag.y > height * 3 / 4 ? 1 : 0) : drag.y < height / 2 ? -1 : 1
                                    onDropped: (d) => {
                                        const src = d.source
                                        if (d.hasUrls || !src || !src.kind) { if (!root.dropMedia(d, -1, modelData.uuid)) d.accepted = false }
                                        else if (src.kind === "doc") App.addToPlaylist(src.payload, -1, modelData.uuid)
                                        else if (src.kind === "item") App.copyPlaylistItem(src.payload, modelData.uuid)
                                        else if (src.kind === "playlist") { if (side) LibraryOps.movePlaylist(src.payload, "", modelData.uuid, side > 0); else LibraryOps.movePlaylist(src.payload, modelData.uuid) }
                                    }
                                }
                                Rectangle { visible: drop.side !== 0; width: parent.width; height: 2; y: drop.side < 0 ? 0 : parent.height - height; color: Theme.select }
                            }
                        }
                    }
                    // drop a playlist on empty space: move to the top level
                    DropArea {
                        anchors.left: parent.left; anchors.right: parent.right
                        y: outline.contentHeight; height: Math.max(0, outline.height - outline.contentHeight)
                        keys: ["playlist"]
                        onDropped: (d) => LibraryOps.movePlaylist(d.source.payload, "")
                    }
                }
            }
        }

        // ---------------- detail
        Item {
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                RowLayout {
                    visible: root.outlineCollapsed
                    Layout.fillWidth: true; Layout.margins: 3; spacing: 2
                    ToolButtonPP { objectName: "outlineUnfold"; iconName: "chevron"; showLabel: false; implicitWidth: 26; implicitHeight: 24; ToolTip.text: qsTr("Show Libraries and Playlists"); onClicked: root.outlineCollapsed = false }
                    ComboBox {
                        objectName: "outlineNavigator"
                        Layout.fillWidth: true; implicitHeight: 24
                        readonly property var places: root.outlineModel.filter(m => m.kind && !m.folder)
                        model: places.map(m => (m.kind === "library" ? "" : "♫ ") + m.name)
                        currentIndex: places.findIndex(m => root.selection === m.kind + ":" + (m.kind === "library" ? m.name : m.uuid))
                        onActivated: (i) => { const m = places[i]; if (m.kind === "library") { App.currentLibrary = m.name; root.selection = "library:" + m.name } else root.selectPlaylist(m.uuid) }
                    }
                    ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 26; implicitHeight: 24; onClicked: plusMenu.popup() }
                }
                // column header (library only); right-click toggles columns
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 20
                    visible: !root.playlistMode
                    color: Theme.panelAlt
                    Row {
                        anchors.fill: parent; anchors.leftMargin: 30
                        Repeater {
                            model: root.columnDefs.filter(c => root.columns.indexOf(c.key) >= 0 || c.key === "name")
                            Item {
                                width: modelData.key === "name" ? parent.width - 30 - (root.columns.filter(k => k !== "name").length * 84) : 84
                                height: parent.height
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    textFormat: Text.PlainText; text: modelData.title + (root.sortKey === modelData.key ? (root.sortDesc ? " ▾" : " ▴") : "")
                                    color: Theme.textDim; font.pixelSize: Theme.tiny; font.bold: true; elide: Text.ElideRight; width: parent.width - 4
                                }
                                MouseArea {
                                    anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: (m) => {
                                        if (m.button === Qt.RightButton) { columnMenu.popup(); return }
                                        if (root.sortKey === modelData.key) root.sortDesc = !root.sortDesc
                                        else { root.sortKey = modelData.key; root.sortDesc = false }
                                    }
                                }
                            }
                        }
                    }
                }
                ListView {
                    id: detail
                    objectName: "detailList"
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    ScrollBar.vertical: ScrollBar {}
                    model: root.playlistMode ? App.playlistItems : root.libraryModel
                    function follow() { if (root.playlistMode && App.selectedItem >= 0) positionViewAtIndex(App.selectedItem, ListView.Contain) }
                    Connections { target: App; function onLiveItemChanged() { Qt.callLater(detail.follow) } }   // Next went on to another item
                    delegate: Rectangle {
                        id: drow
                        width: detail.width
                        objectName: "detailRow"
                        visible: !root.playlistMode || !root.filter || modelData.name.toLowerCase().indexOf(root.filter.toLowerCase()) >= 0   // hidden, not removed: the index is the place in the playlist
                        height: visible ? Theme.rowHeight : 0
                        readonly property var doc: modelData
                        readonly property bool isHeader: modelData.kind === "header"
                        readonly property bool live: root.playlistMode ? App.liveItem === index : App.livePath === modelData.path
                        readonly property bool sel: root.playlistMode ? App.selectedItem === index : App.selectedPath === modelData.path
                        color: isHeader ? modelData.color : sel ? Theme.select : dma.containsMouse ? Theme.panelAlt : "transparent"
                        border.width: isHeader && sel ? 2 : modelData.kind === "placeholder" ? 1 : 0
                        border.color: isHeader ? Theme.select : Theme.textDim
                        Rectangle { visible: rowDrop.containsDrag; width: parent.width; height: 2; color: Theme.select; z: 2 }
                        Icon {
                            id: liveIc
                            visible: drow.live; name: "speaker"; size: 12; color: drow.sel && !drow.isHeader ? Theme.selectInk : Theme.live
                            x: 3; anchors.verticalCenter: parent.verticalCenter
                        }
                        Icon {
                            id: dic
                            visible: !drow.isHeader
                            name: modelData.kind === "placeholder" ? "placeholder" : modelData.missing ? "warning" : modelData.kind === "cue" ? (/\.(mp3|wav|aac|m4a|flac|ogg|aiff?|wma|opus)$/i.test(modelData.file || "") ? "audio" : "media") : "doc"
                            size: 14; x: 16; anchors.verticalCenter: parent.verticalCenter
                            color: modelData.missing ? Theme.warn : drow.sel ? Theme.selectInk : drow.live ? Theme.live : Theme.textDim
                        }
                        Row {
                            anchors.left: dic.right; anchors.leftMargin: 6; anchors.right: parent.right; anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 6
                            Text {
                                width: parent.width - (root.playlistMode ? (badge.visible ? 20 : 0) : root.columns.filter(k => k !== "name").length * 84) - (sched.visible ? 20 : 0) - 4
                                textFormat: Text.PlainText
                                text: modelData.name + (modelData.arrangementName ? "  ·  " + modelData.arrangementName : "")
                                color: drow.isHeader ? Theme.ink(drow.color) : drow.sel ? Theme.selectInk : Theme.text
                                font.family: Theme.font; font.pixelSize: Theme.body; font.bold: drow.isHeader
                                font.italic: modelData.kind === "placeholder"
                                elide: Text.ElideRight
                            }
                            Repeater {
                                model: root.playlistMode ? [] : root.columns.filter(k => k !== "name")
                                Text { width: 78; textFormat: Text.PlainText; text: root.cell(drow.doc, modelData); color: drow.sel ? Theme.selectInk : Theme.textDim; font.pixelSize: Theme.small; elide: Text.ElideRight }
                            }
                            Icon { id: sched; objectName: "scheduledIcon"; visible: root.scheduled.indexOf(root.playlistMode ? modelData.uuid : modelData.path) >= 0; name: "calendar"; size: 13; color: drow.isHeader ? Theme.ink(drow.color) : drow.sel ? Theme.selectInk : Theme.text; anchors.verticalCenter: parent.verticalCenter }
                            Icon { id: badge; visible: !!modelData.announcements; name: "target"; size: 13; color: Theme.announce; anchors.verticalCenter: parent.verticalCenter }
                        }
                        MouseArea {
                            id: dma
                            anchors.fill: parent; hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            drag.target: dragProxy; drag.smoothed: false
                            onPressed: (m) => root.dragStart(dma, m, root.playlistMode ? "item" : "doc", root.playlistMode ? index : modelData.path, modelData.name)
                            onPositionChanged: root.dragMove(dma)
                            onReleased: root.dragFinish()
                            onClicked: (m) => {
                                if (root.playlistMode) App.selectedItem = index
                                else App.selectedPath = modelData.path
                                if (m.button !== Qt.RightButton) return
                                itemMenu.index = index; itemMenu.path = modelData.path || ""; itemMenu.name = modelData.name
                                itemMenu.kind = modelData.kind || "presentation"; itemMenu.announcements = !!modelData.announcements
                                if (root.playlistMode) itemMenu.arrangement = modelData.arrangement || ""
                                else { chosen.path = modelData.path; itemMenu.arrangement = chosen.arrangement }
                                itemMenu.popup()
                            }
                            onDoubleClicked: if (modelData.kind === "cue") App.triggerItem(index)
                                             else if (drow.isHeader || modelData.kind === "placeholder") root.rename(qsTr("Rename"), modelData.name, t => App.renamePlaylistItem(index, t))
                        }
                        DropArea {
                            id: rowDrop
                            anchors.fill: parent
                            enabled: root.playlistMode
                            keys: ["doc", "item", "text/uri-list", "application/x-openpresenter-media"]
                            onDropped: (d) => root.dropOnItem(d, index)
                        }
                    }
                    // drop below the last row: append / move to end; files from the desktop: import, in a library anywhere on the list
                    DropArea {
                        anchors.left: parent.left; anchors.right: parent.right
                        y: root.playlistMode ? detail.contentHeight : detail.contentY; height: root.playlistMode ? Math.max(Theme.rowHeight, detail.height - detail.contentHeight) : detail.height
                        keys: ["doc", "item", "text/uri-list", "application/x-openpresenter-media"]
                        onDropped: (d) => {
                            if (root.dropMedia(d, -1)) return
                            if (d.hasUrls) { porter.bring(d.urls.map(String).filter(u => !App.isMediaFile(u)), root.playlistMode); return }
                            if (!root.playlistMode) return
                            if (d.source.kind === "item") App.movePlaylistItem(d.source.payload, App.playlistItems.length - 1)
                            else App.addToPlaylist(d.source.payload)
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: Theme.footerHeight; color: Theme.toolbar
                    RowLayout {
                        anchors.fill: parent; anchors.margins: 3
                        ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 26; implicitHeight: 24; onClicked: root.playlistMode ? playlistPlus.popup() : newPresDialog.open() }
                        TextField {
                            objectName: "libraryFilter"
                            Layout.fillWidth: true; implicitHeight: 22
                            placeholderText: qsTr("Filter")
                            font.pixelSize: Theme.small
                            color: Theme.text
                            background: Rectangle { color: Theme.field }
                            onTextChanged: root.filter = text
                        }
                    }
                }
            }
        }
    }

    ImportExport { id: porter }

    Menu {
        id: plusMenu
        MenuItem { text: qsTr("New Presentation…"); onTriggered: newPresDialog.open() }
        MenuItem { text: qsTr("New Library"); onTriggered: root.askNew("library") }
        MenuItem { text: qsTr("New Playlist"); onTriggered: root.askNew("playlist") }
        MenuItem { text: qsTr("New Playlist Folder"); onTriggered: root.askNew("folder") }
        Menu {
            id: templMenu
            title: qsTr("New Playlist from Template")
            enabled: templates.count > 0
            Instantiator {
                id: templates
                model: LibraryOps.playlistTemplates()
                delegate: MenuItem { text: modelData; onTriggered: root.selectPlaylist(LibraryOps.newPlaylistFromTemplate(modelData)) }
                onObjectAdded: (i, o) => templMenu.insertItem(i, o)
                onObjectRemoved: (i, o) => templMenu.removeItem(o)
            }
        }
        Menu {
            id: templDeleteMenu
            title: qsTr("Delete Playlist Template")
            enabled: templates.count > 0
            Instantiator {
                model: templates.model
                delegate: MenuItem { text: modelData; onTriggered: if (!LibraryOps.deletePlaylistTemplate(modelData)) root.fail(qsTr("The template “%1” could not be moved to the trash.").arg(modelData)) }
                onObjectAdded: (i, o) => templDeleteMenu.insertItem(i, o)
                onObjectRemoved: (i, o) => templDeleteMenu.removeItem(o)
            }
        }
        onAboutToShow: templates.model = LibraryOps.playlistTemplates()
        MenuSeparator {}
        MenuItem { text: qsTr("Import…"); onTriggered: porter.importFiles(root.playlistMode) }
    }
    Menu {
        id: playlistPlus
        MenuItem { text: qsTr("New Header"); onTriggered: root.askNew("header") }
        MenuItem { text: qsTr("New Placeholder"); onTriggered: App.addPlaceholder(qsTr("Placeholder"), App.selectedItem >= 0 ? App.selectedItem + 1 : -1) }
        MenuItem { text: qsTr("Add Presentation…"); onTriggered: porter.importFiles(true) }
        MenuItem { text: qsTr("Add Media…"); onTriggered: porter.addMedia() }
    }
    Menu {
        id: libraryMenu
        property string name
        MenuItem { text: qsTr("Rename"); onTriggered: root.rename(qsTr("Rename Library"), libraryMenu.name, t => { if (!LibraryOps.renameLibrary(libraryMenu.name, t)) root.fail(qsTr("The library was not renamed. There may already be one called “%1”.").arg(t)) }) }
        MenuItem { text: qsTr("Delete"); enabled: App.libraries.length > 1; onTriggered: { deleteLib.name = libraryMenu.name; deleteLib.open() } }
        MenuItem { text: qsTr("Reveal in File Manager"); onTriggered: LibraryOps.reveal(App.libraryDir(libraryMenu.name)) }
        MenuSeparator {}
        MenuItem { text: qsTr("Export…"); onTriggered: porter.exportLibrary(libraryMenu.name) }
    }
    Menu {
        id: playlistMenu
        property string uuid; property string name; property bool folder
        MenuItem { text: qsTr("New Playlist"); visible: playlistMenu.folder; height: visible ? implicitHeight : 0
                   onTriggered: root.askNew("playlist", playlistMenu.uuid) }
        MenuItem { text: qsTr("New Folder"); visible: playlistMenu.folder; height: visible ? implicitHeight : 0
                   onTriggered: root.askNew("folder", playlistMenu.uuid) }
        MenuItem { text: qsTr("Rename"); onTriggered: root.rename(qsTr("Rename Playlist"), playlistMenu.name, t => App.renamePlaylist(playlistMenu.uuid, t)) }
        MenuItem { text: qsTr("Hot Key…"); enabled: !playlistMenu.folder; onTriggered: hotKeys.ask(playlistMenu.name, (App.playlists.find(p => p.uuid === playlistMenu.uuid) || {}).hotKey || "", (k) => App.setPlaylistHotKey(playlistMenu.uuid, k)) }
        MenuItem { text: qsTr("Duplicate"); onTriggered: LibraryOps.duplicatePlaylist(playlistMenu.uuid) }
        MenuItem { text: qsTr("Delete"); onTriggered: root.deletePlaylist(playlistMenu.uuid) }
        Menu {
            title: qsTr("Move to")
            MenuItem { text: qsTr("Top Level"); onTriggered: LibraryOps.movePlaylist(playlistMenu.uuid, "") }
            Repeater { model: root.folders.filter(f => f.uuid !== playlistMenu.uuid)
                       MenuItem { text: modelData.name; onTriggered: LibraryOps.movePlaylist(playlistMenu.uuid, modelData.uuid) } }
        }
        MenuSeparator {}
        MenuItem { text: qsTr("Save as Playlist Template"); enabled: !playlistMenu.folder; onTriggered: LibraryOps.saveAsPlaylistTemplate(playlistMenu.uuid) }
        MenuItem { text: qsTr("Export…"); onTriggered: porter.exportPlaylist(playlistMenu.uuid) }
        MenuItem { text: qsTr("Check Playlist…"); enabled: !playlistMenu.folder; onTriggered: checker.ask(playlistMenu.uuid) }
        MenuItem { text: qsTr("Print Running Order…"); enabled: !playlistMenu.folder; onTriggered: LibraryOps.printRunningOrder(playlistMenu.uuid) }
    }
    Menu {
        id: itemMenu
        property int index: -1
        property string path; property string name; property string kind; property string arrangement
        property bool announcements
        readonly property bool isPres: path.length > 0
        onAboutToShow: arrangementsRep.model = isPres ? LibraryOps.arrangements(path) : []
        // a playlist item has its own arrangement; in a library it is the one the presentation opens with
        function arrange(a) { if (root.playlistMode) App.setPlaylistItemArrangement(index, a); else { chosen.path = path; chosen.arrangement = a } }
        Menu {
            title: qsTr("Add to")
            enabled: itemMenu.isPres
            Repeater {
                model: App.playlists.filter(p => !p.folder)
                MenuItem { text: modelData.name; onTriggered: App.addToPlaylist(itemMenu.path, -1, modelData.uuid) }
            }
        }
        Menu {
            title: qsTr("Arrangement")
            enabled: itemMenu.isPres
            MenuItem { text: qsTr("Master"); checkable: true; checked: !itemMenu.arrangement; onTriggered: itemMenu.arrange("") }
            Repeater {
                id: arrangementsRep
                MenuItem { text: modelData.name; checkable: true; checked: itemMenu.arrangement === modelData.uuid
                           onTriggered: itemMenu.arrange(modelData.uuid) }
            }
        }
        Menu {
            title: qsTr("Destination")
            enabled: itemMenu.isPres && root.playlistMode
            MenuItem { text: qsTr("Presentation"); checkable: true; checked: !itemMenu.announcements; onTriggered: LibraryOps.setItemDestination(itemMenu.index, false) }
            MenuItem { text: qsTr("Announcements"); checkable: true; checked: itemMenu.announcements; onTriggered: LibraryOps.setItemDestination(itemMenu.index, true) }
        }
        MenuSeparator {}
        MenuItem { text: qsTr("Play"); visible: itemMenu.kind === "cue"; height: visible ? implicitHeight : 0; onTriggered: App.triggerItem(itemMenu.index) }
        MenuItem { text: qsTr("Rename"); enabled: itemMenu.isPres || root.playlistMode
                   onTriggered: itemMenu.isPres ? root.rename(qsTr("Rename Presentation"), itemMenu.name, t => App.renamePresentation(itemMenu.path, t))
                                                : root.rename(qsTr("Rename"), itemMenu.name, t => App.renamePlaylistItem(itemMenu.index, t)) }
        MenuItem { text: qsTr("Color…"); visible: itemMenu.kind === "header"; height: visible ? implicitHeight : 0
                   onTriggered: { headerColor.index = itemMenu.index; headerColor.selectedColor = App.playlistItems[itemMenu.index].color; headerColor.open() } }
        MenuItem { text: qsTr("Duplicate"); enabled: itemMenu.isPres; onTriggered: App.duplicatePresentation(itemMenu.path) }
        MenuItem { text: qsTr("Reveal in Library"); enabled: itemMenu.isPres && root.playlistMode
                   onTriggered: root.reveal(itemMenu.path) }
        MenuItem { text: qsTr("Reveal in File Manager"); enabled: itemMenu.isPres; onTriggered: LibraryOps.reveal(itemMenu.path) }
        MenuItem { text: root.playlistMode ? qsTr("Remove from Playlist") : qsTr("Delete")
                   onTriggered: {
                       if (root.playlistMode) App.removePlaylistItem(itemMenu.index)
                       else if (!App.deletePresentation(itemMenu.path)) root.fail(qsTr("“%1” could not be moved to the trash. The file was kept.").arg(itemMenu.name))
                   } }
        MenuSeparator {}
        Menu {
            title: qsTr("Export")
            enabled: itemMenu.isPres
            MenuItem { text: qsTr("Presentation…"); onTriggered: porter.exportPresentation(itemMenu.path) }
            MenuItem { text: qsTr("Bundle…"); onTriggered: porter.exportBundle(itemMenu.path) }
            MenuItem { text: qsTr("Text…"); onTriggered: porter.exportText(itemMenu.path) }
        }
    }
    SlidesModel { id: chosen }
    ColorDialog { id: headerColor; property int index: -1; onAccepted: App.setHeaderColor(index, selectedColor) }
    Menu {
        id: columnMenu
        Repeater {
            model: root.columnDefs.filter(c => c.key !== "name")
            MenuItem { text: modelData.title; checkable: true; checked: root.columns.indexOf(modelData.key) >= 0; onTriggered: root.toggleColumn(modelData.key) }
        }
    }

    Dialog {
        id: newPresDialog
        objectName: "newPresentationDialog"
        title: qsTr("New Presentation")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: presName; width: 260; placeholderText: qsTr("Name"); onAccepted: newPresDialog.accept() }
        onOpened: { presName.text = ""; presName.forceActiveFocus() }
        onAccepted: {
            const p = App.newPresentation(presName.text)
            if (!p) return
            if (root.playlistMode && App.currentPlaylist) { App.addToPlaylist(p); App.selectedItem = App.playlistItems.length - 1 }
            else App.selectedPath = p
        }
    }
    Dialog {
        id: renameDialog
        objectName: "libraryNameDialog"
        property var apply
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: renameField; width: 260; onAccepted: renameDialog.accept() }
        onOpened: { renameField.selectAll(); renameField.forceActiveFocus() }
        onAccepted: if (renameField.text.trim() && apply) apply(renameField.text.trim())
    }
    Dialog {
        id: deleteLib
        property string name
        title: qsTr("Delete Library")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Yes | Dialog.No
        Label { textFormat: Text.PlainText; text: qsTr("Move the library “%1” and its presentations to the trash?").arg(deleteLib.name) }
        onAccepted: if (!LibraryOps.deleteLibrary(name)) root.fail(qsTr("The library “%1” could not be moved to the trash. Its files were kept.").arg(name))
    }
    Dialog {
        id: deleteList
        objectName: "deletePlaylistDialog"
        property string uuid
        property string text
        title: qsTr("Delete Playlist")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Yes | Dialog.No
        Label { width: 320; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: deleteList.text + "\n" + qsTr("This cannot be undone. The presentations and media files stay.") }
        onAccepted: App.deletePlaylist(uuid)
    }
    Dialog {
        id: errorDialog
        title: qsTr("Could Not Complete")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok
        Label { id: errorText; width: 320; wrapMode: Text.Wrap }
    }
    SheetEdge {}
}
