import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// One presentation of the slide view: title bar, arrangement strip and slides (Grid / Table / Easy).
// Alone it fills the view and scrolls. In a Continuous Playlist (feed set) it is a row of that list, as tall as its
// slides, and only the tiles in sight exist. Playlist headers, media and placeholders are a bar.
Item {
    id: sec
    required property var view             // SlideGrid
    property ListView feed: null
    property int itemIndex: -1             // in the playlist, -1 = not a playlist item
    property var item: null
    readonly property string kind: item ? item.kind || "" : "presentation"
    readonly property bool titled: kind === "presentation" && !(item && item.missing)
    readonly property string path: !titled ? "" : item ? item.path : view.path
    readonly property bool active: !feed || App.selectedItem === itemIndex
    readonly property bool live: path !== "" && App.livePath === path && (itemIndex < 0 || App.liveItem === itemIndex)
    // the announcement on air has a layer of its own, beside the live slide
    readonly property int announcedRow: path !== "" && Screens.announcementPath === path && (itemIndex < 0 || Screens.announcementItem === item.uuid) ? Screens.announcementRow : -1
    // the live slide stays in view while the show goes on; a section that comes into being moves nothing
    readonly property int liveRow: live ? App.liveRow : -1
    property bool ready: false
    Component.onCompleted: ready = true
    onLiveRowChanged: if (ready && liveRow >= 0) Qt.callLater(followLive)
    onHeightChanged: if (ready && !feed && liveRow >= 0) Qt.callLater(followLive)   // the panels around it move while they are laid out
    function followLive() { if (titled && liveRow >= 0 && typeof showRow === "function") showRow(liveRow) }   // not one that is being taken away
    readonly property bool isTable: view.viewMode === "table"
    readonly property string key: item ? item.uuid || "" : "single"
    readonly property bool grouped: view.groupedGrid
    // Slides by Group in Grid/Easy: the grid cells, slide rows with -1 padding so each group starts a new row
    readonly property var cells: {
        if (slides.count < 0 || !grouped) return []
        const out = []
        let prev
        for (let r = 0; r < slides.count; ++r) {
            const g = slides.get(r).groupId
            if (r > 0 && g !== prev) while (out.length % view.columns) out.push(-1)
            out.push(r); prev = g
        }
        return out
    }
    readonly property int groupBars: {
        if (slides.count < 0 || !feed || !isTable || !view.opt("table", "byGroup", true)) return 0
        let n = 0, prev = ""
        for (let r = 0; r < slides.count; ++r) { const g = slides.get(r).groupId; if (g && g !== prev) ++n; prev = g }
        return n
    }
    readonly property real bodyY: head.height + strip.height
    readonly property real gridFull: Math.ceil(grid.count / view.columns) * grid.cellHeight
    readonly property real tableFull: slides.count * 96 + groupBars * 26
    height: !titled ? bar.height + 2 : bodyY + (isTable ? tableFull : gridFull + 10) + 8

    function indexes(d) { return d.getDataAsString("application/x-openpresenter-media").split(",").map(Number) }   // cues of the Media Bin in a drag
    // the slide view's commands work on the selected section
    function activate() { if (itemIndex >= 0 && App.selectedItem !== itemIndex) { view.quiet = true; App.selectedItem = itemIndex; view.quiet = false } }
    function hit(row, cue, e) {
        activate()
        if (e.button === Qt.RightButton) { if (view.rows.indexOf(row) < 0) view.pick(row, 0); view.openMenu(cue) }
        else if (e.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) view.pick(row, e.modifiers)   // selects, never triggers
        else { view.pick(row, 0); App.trigger(path, cue, row, itemIndex) }
    }
    // the slide, with the others of the selection it belongs to
    function dragged(row) { return JSON.stringify({ path: path, key: key, rows: active && view.rows.indexOf(row) >= 0 ? view.rows : [row] }) }
    function moveSlides(to, rows) {
        view.slideOp(() => { const c = SlideOps.moveSlides(path, rows, to.row, to.side, slides.arrangement || "-"); return c.length ? c : undefined })
    }
    function showRow(row) {
        const cell = grouped ? cells.indexOf(row) : row
        if (!feed) {
            const v = isTable ? table : grid, i = isTable ? row : cell
            v.positionViewAtIndex(i, isTable ? ListView.Contain : GridView.Contain)
            v.forceLayout()   // or a far row has no item yet
            const at = v.itemAtIndex(i), hidden = at ? at.y + at.height - v.contentY - v.height + view.inset : 0
            if (hidden > 0) v.contentY += hidden   // it was behind the footer
            return
        }
        const h = isTable ? 122 : grid.cellHeight   // a table row may have a group bar on it
        const y = sec.y + bodyY + (isTable ? row * 96 : Math.floor(cell / view.columns) * h)
        if (y < feed.contentY) feed.contentY = y
        else if (y + h > feed.contentY + feed.height - view.inset) feed.contentY = Math.min(y, y + h + 10 - feed.height + view.inset)
        grid.sync()
    }

    // The slide under a drag; for media also the space between two (side -1: before the slide, 1: after it) and the empty area,
    // which is after the last slide. null = nowhere. box: what to mark, in the coordinates of the drop area
    function spot(x, y, media, many) {
        const view = isTable ? table : grid, p = drops.mapToItem(view.contentItem, x, y)
        const last = slides.count - 1
        let row = -1, at = null, along = 0, length = 1
        if (isTable) {
            row = table.indexAt(1, p.y)
            at = row < 0 ? null : table.itemAtIndex(row)
            if (at) { along = p.y - at.y; length = at.height }
        } else {
            const col = Math.max(0, Math.min(sec.view.columns - 1, Math.floor(p.x / grid.cellWidth)))
            const i = Math.max(0, Math.floor(p.y / grid.cellHeight)) * sec.view.columns + col
            row = i >= grid.count ? -1 : grouped ? cells[i] : i
            at = row < 0 ? null : grid.itemAtIndex(i)
            if (at) { along = p.x - at.x; length = at.width }
        }
        const edge = Math.min(24, length / 5)
        let side = !media ? 0 : many ? (along < length / 2 ? -1 : 1) : along < edge ? -1 : along > length - edge ? 1 : 0
        if (!at) {
            if (!media) return null
            side = 1
            if (isTable) {   // a group bar: before its first slide
                for (let i = 0; i <= last && !at; ++i) { const it = table.itemAtIndex(i); if (it && it.y >= p.y) { at = it; row = i; side = -1 } }
                if (!at) { row = last; at = table.itemAtIndex(last) }
            } else {         // beside the last slide of a group, or past the end
                let i = Math.min(grid.count - 1, Math.max(0, Math.floor(p.y / grid.cellHeight)) * sec.view.columns + sec.view.columns - 1)
                while (i > 0 && grouped && cells[i] < 0) --i
                row = grouped ? cells[i] ?? -1 : i
                at = grid.itemAtIndex(i)
            }
        }
        if (!at) return { row: last, side: 1, box: Qt.rect(4, 4, drops.width - 8, 4) }
        const o = view.contentItem.mapToItem(drops, at.x, at.y)
        return { row: row, side: side, box: side === 0 ? Qt.rect(o.x, o.y, at.width, at.height)
                                          : isTable ? Qt.rect(o.x, Math.max(0, side < 0 ? o.y - 2 : o.y + at.height - 2), at.width, 4)
                                          : Qt.rect(side < 0 ? o.x - 7 : o.x + at.width + 3, o.y, 4, at.height) }
    }

    SlidesModel { id: slides; path: sec.path; itemArrangement: sec.view.arrangementOf(sec.item) }

    // title bar
    Rectangle {
        id: head
        objectName: "sectionTitle"
        width: parent.width; height: sec.titled ? Theme.headerHeight : 0
        visible: sec.titled
        color: Theme.toolbar
        MouseArea { anchors.fill: parent; onClicked: sec.activate() }
        Rectangle { visible: !!sec.feed && sec.active; width: 4; height: parent.height; color: Theme.select }
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 6
            spacing: 8
            Text {
                text: sec.path ? DocStore.name(sec.path) : ""
                textFormat: Text.PlainText
                color: Theme.text; font.family: Theme.font; font.pixelSize: 13; font.weight: Font.DemiBold
                elide: Text.ElideRight; Layout.fillWidth: true
            }
            Text {
                visible: slides.arrangement !== ""
                text: strip.arrangementName
                textFormat: Text.PlainText
                color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.small
                elide: Text.ElideRight; Layout.maximumWidth: head.width / 3
            }
            ToolButtonPP {
                id: destBtn
                objectName: sec.active ? "destination" : ""
                property bool own: Screens.isAnnouncement(sec.path)
                readonly property bool ann: own || !!(sec.item && sec.item.announcements)
                Connections { target: DocStore; function onDocumentChanged() { destBtn.own = Screens.isAnnouncement(sec.path) } }
                Connections { target: sec; function onPathChanged() { destBtn.own = Screens.isAnnouncement(sec.path) } }
                iconName: "target"; showLabel: false; implicitWidth: 30; tint: ann ? Theme.announce : Theme.text
                ToolTip.text: qsTr("Destination: %1").arg(ann ? qsTr("Announcements") : qsTr("Presentation"))
                onClicked: { sec.activate(); destMenu.popup() }
                Menu {
                    id: destMenu
                    MenuItem { text: qsTr("Presentation"); onTriggered: Screens.setDestination(sec.path, false, sec.itemIndex) }
                    MenuItem { text: qsTr("Announcements"); onTriggered: Screens.setDestination(sec.path, true, sec.itemIndex) }
                }
            }
            ToolButtonPP { iconName: "transition"; showLabel: false; implicitWidth: 30; tint: Theme.live; ToolTip.text: qsTr("Transition"); onClicked: { sec.activate(); Screens.openWindow("transitions:presentation") } }
            ToolButtonPP { objectName: "arrangementButton"; iconName: "arrangement"; showLabel: false; implicitWidth: 30; active: strip.visible; onClicked: { sec.activate(); sec.view.stripFor = strip.visible ? "" : sec.key } ToolTip.text: qsTr("Arrangements") }
            ToolButtonPP { iconName: "timeline"; showLabel: false; implicitWidth: 30; objectName: sec.active ? "timelineButton" : ""; active: sec.active && sec.view.timelineOpen; ToolTip.text: qsTr("Timeline")
                           onClicked: { const same = sec.active; sec.activate(); sec.view.timelineOpen = !same || !sec.view.timelineOpen } }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
    }

    // arrangement strip (ArrangementStrip.qml: menu, manager, drag group tokens)
    ArrangementStrip {
        id: strip
        visible: sec.titled && sec.view.stripFor === sec.key
        y: head.height; width: parent.width; height: visible ? implicitHeight : 0
        slides: slides
        path: sec.path
        itemIndex: sec.itemIndex
    }

    // header, media, placeholder
    Loader {
        id: bar
        active: !sec.titled && sec.item !== null
        width: parent.width
        sourceComponent: PlaylistItemBar { objectName: sec.active ? "itemBar" : ""; item: sec.item; itemIndex: sec.itemIndex; active: sec.active; onPicked: sec.activate() }
    }

    GridView {
        id: grid
        objectName: sec.active ? "slideGrid" : ""
        readonly property var cells: sec.cells
        visible: sec.titled && !sec.isTable
        width: parent.width
        // in the feed the grid is a window on its slides that stays in sight while the list scrolls
        readonly property real shift: sec.feed ? Math.max(0, Math.min(sec.feed.contentY - sec.y - sec.bodyY - 10, sec.gridFull - height)) : 0
        y: sec.bodyY + (sec.feed ? 10 + shift : 0)
        height: sec.feed ? Math.min(sec.gridFull, sec.feed.height) : sec.height - sec.bodyY
        function sync() { if (sec.feed && contentY !== shift) contentY = shift }
        onShiftChanged: sync()
        onContentYChanged: sync()
        onCountChanged: Qt.callLater(sync)
        interactive: !sec.feed
        acceptedButtons: Qt.NoButton   // a finger scrolls, the mouse drags slides
        cacheBuffer: sec.feed ? 0 : 320
        bottomMargin: sec.feed ? 0 : sec.view.inset
        clip: !sec.feed
        // Slides by Group: each group starts a new row; -1 cells are the padding
        model: sec.grouped ? sec.cells : slides
        leftMargin: 12; topMargin: sec.feed ? 0 : 10; rightMargin: 8
        readonly property int gap: 12
        readonly property real tileW: Math.max(20, Math.floor((width - 20) / sec.view.columns))
        cellWidth: tileW
        cellHeight: (tileW - gap) * 9 / 16 + 22 + gap
        ScrollBar.vertical: ScrollBar { visible: !sec.feed }
        delegate: SlideTile {
            id: tileCell
            required property int index
            required property var model
            readonly property int row: sec.grouped ? (sec.cells[index] ?? -1) : index
            readonly property var m: !sec.grouped ? model : row >= 0 && slides.count >= 0 ? slides.get(row) : ({})
            visible: row >= 0
            width: grid.cellWidth - grid.gap
            height: grid.cellHeight - grid.gap
            path: sec.path
            cue: m.cue ?? -1
            number: m.number ?? 0
            group: m.group ?? ""
            groupColor: m.groupColor ?? "#555"
            label: m.label ?? ""
            labelColor: m.labelColor || "transparent"
            hotKey: m.hotKey ?? ""
            actions: m.actions ?? []
            advance: m.advance ?? 0
            media: m.media ?? ({})
            missing: m.missing ?? []
            text: m.text ?? ""
            easy: sec.view.viewMode === "easy" || KeyMap.peek
            easySize: sec.view.easySize
            easyFont: sec.view.opt("easy", "font", Theme.font)
            easyColor: sec.view.opt("easy", "color", Theme.text)
            easyBold: sec.view.opt("easy", "bold", false)
            easyItalic: sec.view.opt("easy", "italic", false)
            easyAlign: sec.view.opt("easy", "align", 1)
            easyTruncate: sec.view.opt("easy", "truncate", "end")
            showActions: sec.view.showActions
            enabled: m.enabled ?? true
            live: sec.live && App.liveRow === row
            announced: row >= 0 && sec.announcedRow === row
            selected: sec.active && sec.view.rows.indexOf(row) >= 0
            SlideDrag { carrier: slideCarrier; payload: tileCell.row >= 0 ? sec.dragged(tileCell.row) : "" }
            onClicked: (e) => sec.hit(row, tileCell.cue, e)
            onDoubleClicked: { sec.activate(); sec.view.editSlide(tileCell.cue) }
        }
    }

    // ponytail: in the feed a table section makes all its rows at once, only sections out of sight are skipped; window it like the grid if tables get long
    ListView {
        id: table
        objectName: sec.active ? "slideTable" : ""
        visible: sec.titled && sec.isTable
        y: sec.bodyY; width: parent.width
        height: sec.feed ? sec.tableFull : sec.height - sec.bodyY
        interactive: !sec.feed
        acceptedButtons: Qt.NoButton   // a finger scrolls, the mouse drags slides
        cacheBuffer: sec.feed ? 0 : 320
        bottomMargin: sec.feed ? 0 : sec.view.inset
        clip: !sec.feed
        model: sec.isTable ? slides : null
        ScrollBar.vertical: ScrollBar { visible: !sec.feed }
        // U1: a label row at the top of each group, with the group colour (Slides by Group, on by default here)
        section.property: sec.view.opt("table", "byGroup", true) ? "groupId" : ""
        section.delegate: Rectangle {
            id: bar2
            required property string section
            readonly property var g: { if (slides.count < 0) return undefined; return slides.groups.find(x => x.uuid === bar2.section) }
            objectName: "tableGroupHeader"
            width: table.width; height: g ? 26 : 0
            visible: !!g
            color: Theme.toolbar
            Rectangle { x: 12; anchors.verticalCenter: parent.verticalCenter; width: 4; height: 12; color: bar2.g ? bar2.g.color : "transparent" }
            Text { x: 22; anchors.verticalCenter: parent.verticalCenter; text: bar2.g ? bar2.g.name : ""; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.font; font.pixelSize: 12; font.weight: Font.DemiBold }
        }
        delegate: Rectangle {
            id: trow
            objectName: "tableRow"
            required property int index
            required property var model
            width: table.width; height: 96
            readonly property bool picked: sec.active && sec.view.rows.indexOf(index) >= 0
            readonly property color base: sec.view.opt("table", "bg", "transparent")
            color: base.a > 0 ? (index % 2 ? Qt.darker(base, 1.08) : base) : index % 2 ? Theme.panel : Theme.panelAlt
            border.color: sec.live && App.liveRow === index ? Theme.live : sec.announcedRow === index ? Theme.announce : picked ? Theme.select : "transparent"
            border.width: 2
            Rectangle { width: 3; height: parent.height; color: trow.model.groupColor }
            Rectangle { visible: trow.picked; anchors.fill: parent; color: Theme.select; opacity: 0.18 }
            Column {
                id: num
                x: 12; y: 8; width: 34
                Text { textFormat: Text.PlainText; objectName: "tableNumber"; text: trow.model.number; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.body; font.bold: true }
                Text { objectName: "tableLabel"; width: parent.width; text: trow.model.label; textFormat: Text.PlainText; visible: text.length > 0; color: trow.model.labelColor || Theme.textDim; font.pixelSize: Theme.tiny; wrapMode: Text.Wrap }
            }
            Rectangle {
                id: thumbBox
                anchors { left: num.right; top: parent.top; bottom: parent.bottom; margins: 4 }
                width: (height - 4) * 16 / 9 + 4
                color: sec.view.thumbBg.a > 0 ? sec.view.thumbBg : "transparent"
                SlideThumb { anchors.fill: parent; anchors.margins: 2; path: sec.path; cue: trow.model.cue; media: trow.model.media }
                MissingBadge { missing: trow.model.missing; x: 6; y: 6 }
            }
            Text {
                anchors { left: thumbBox.right; leftMargin: 12; right: notesText.left; top: parent.top; topMargin: 8; bottom: parent.bottom; bottomMargin: 8 }
                readonly property string trunc: sec.view.opt("table", "truncate", "end")
                text: trunc === "end" ? trow.model.text : trow.model.text.replace(/\s*\n\s*/g, " / ")
                textFormat: Text.PlainText
                color: sec.view.opt("table", "color", Theme.text)
                font.family: sec.view.opt("table", "font", Theme.font); font.pixelSize: sec.view.opt("table", "size", Theme.body)
                font.bold: sec.view.opt("table", "bold", false); font.italic: sec.view.opt("table", "italic", false)
                horizontalAlignment: [Text.AlignLeft, Text.AlignHCenter, Text.AlignRight][sec.view.opt("table", "align", 0)]
                wrapMode: trunc === "end" ? Text.Wrap : Text.NoWrap
                elide: ({ start: Text.ElideLeft, middle: Text.ElideMiddle, end: Text.ElideRight })[trunc]
            }
            Text {
                id: notesText
                width: parent.width * 0.25
                anchors { right: parent.right; rightMargin: 10; top: parent.top; topMargin: 8; bottom: parent.bottom }
                text: trow.model.notes; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.small
                wrapMode: Text.Wrap; elide: Text.ElideRight
            }
            SlideDrag { carrier: slideCarrier; payload: sec.dragged(trow.index) }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: (e) => sec.hit(trow.index, trow.model.cue, e)
                onDoubleClicked: (e) => { if (e.button === Qt.LeftButton && !(e.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) { sec.activate(); sec.view.editSlide(trow.model.cue) } }
            }
        }
    }

    Item {
        id: slideCarrier
        property string payload
        function carry(what) { payload = what; Qt.callLater(go) }   // not from inside the slide's own event
        function go() { Drag.active = true }
        Drag.onDragFinished: Drag.active = false
        Drag.dragType: Drag.Automatic
        Drag.supportedActions: Qt.CopyAction
        Drag.mimeData: ({ "application/x-openpresenter-slides": payload })
    }

    // Drops on the slides: media, video inputs, items of Show Controls, actions of the palette, files of the file manager
    DropArea {
        id: drops
        objectName: sec.active ? "slideDrops" : ""
        readonly property bool lastInFeed: !!sec.feed && sec.itemIndex === sec.feed.count - 1
        property string kind
        property int files: 0
        property var at: null
        visible: sec.titled
        y: sec.bodyY; width: parent.width
        height: Math.max(sec.height - sec.bodyY, lastInFeed ? sec.feed.contentY + sec.feed.height - sec.y - sec.bodyY : 0)   // the rest of the list is its empty area
        function track(d) { px = d.x; py = d.y; retrack() }
        function retrack() { at = sec.spot(px, py, kind === "media" || kind === "files" || kind === "slides", files > 1 || kind === "slides") }
        // near the upper or lower edge what is out of sight comes in
        property real px: 0
        property real py: 0
        readonly property Flickable scroller: sec.feed || (sec.isTable ? table : grid)
        Timer {
            interval: 30; repeat: true; running: drops.containsDrag && !!drops.kind
            onTriggered: {
                const s = drops.scroller, y = drops.mapToItem(s, drops.px, drops.py).y, was = s.contentY
                const by = y < 36 ? -14 : y > s.height - 36 - (sec.view.inset || 0) ? 14 : 0
                if (!by) return
                s.contentY = Math.max(s.originY - s.topMargin, Math.min(was + by, Math.max(s.originY - s.topMargin, s.originY + s.contentHeight + s.bottomMargin - s.height)))
                if (sec.feed) drops.py += s.contentY - was   // the area moved under the pointer
                if (s.contentY !== was) drops.retrack()
            }
        }
        onEntered: (d) => {
            kind = ["slides", "media", "input", "target", "action"].find(k => d.formats.indexOf("application/x-openpresenter-" + k) >= 0) || (d.hasUrls ? "files" : "")
            files = kind === "files" ? MediaPlaylists.localMedia(d.urls).length : kind === "media" ? sec.indexes(d).length : 0
            const own = kind === "slides" ? JSON.parse(d.getDataAsString("application/x-openpresenter-slides")) : null   // of this song, in this place of the playlist
            if (!kind || (kind === "files" && !files) || (own && (own.path !== sec.path || own.key !== sec.key))) { kind = ""; d.accepted = false; return }
            track(d)
        }
        onPositionChanged: (d) => track(d)
        onExited: at = null
        onDropped: (d) => {
            track(d)
            const to = at, cue = to ? slides.cueAt(to.row) : -1, data = d.getDataAsString("application/x-openpresenter-" + kind)
            at = null
            if (!to || (to.side === 0 && cue < 0)) { d.accepted = false; return }
            d.accept(Qt.CopyAction)
            sec.activate()
            if (kind === "slides") sec.moveSlides(to, JSON.parse(data).rows)
            else if (kind === "files") MediaPlaylists.dropFiles(sec.path, cue, to.side, d.urls)
            else if (kind === "media" && to.side) MediaPlaylists.addSlides(sec.path, cue, to.side, sec.indexes(d))
            else if (kind === "media") sec.view.slideOp(() => { MediaPlaylists.addToSlide(sec.path, cue, sec.indexes(d)[0]) })
            else if (kind === "input") sec.view.slideOp(() => { LiveVideo.addToSlide(sec.path, cue, data) })
            else if (kind === "action") sec.view.addAction(data, cue)
            else { const a = JSON.parse(data), type = a.type; delete a.type; sec.view.addAction(type, cue, a) }
        }
        Rectangle {
            objectName: "dropMark"
            readonly property var box: drops.at ? drops.at.box : Qt.rect(0, 0, 0, 0)
            visible: drops.containsDrag && !!drops.at
            x: box.x; y: box.y; width: box.width; height: box.height;
            color: drops.at && drops.at.side ? Theme.media : "transparent"
            border.color: Theme.media; border.width: 3
        }
    }
}
