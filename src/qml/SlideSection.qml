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
    readonly property real tableFull: slides.count * 96 + groupBars * 22
    height: !titled ? bar.height + 2 : bodyY + (isTable ? tableFull : gridFull + 10) + 8

    // the slide view's commands work on the selected section
    function activate() { if (itemIndex >= 0 && App.selectedItem !== itemIndex) { view.quiet = true; App.selectedItem = itemIndex; view.quiet = false } }
    function hit(row, cue, e) {
        activate()
        if (e.button === Qt.RightButton) { if (view.rows.indexOf(row) < 0) view.pick(row, 0); view.openMenu(cue) }
        else if (e.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) view.pick(row, e.modifiers)   // selects, never triggers
        else { view.pick(row, 0); App.trigger(path, cue, row, itemIndex) }
    }
    function showRow(row) {
        const cell = grouped ? cells.indexOf(row) : row
        if (!feed) { grid.positionViewAtIndex(cell, GridView.Contain); table.positionViewAtIndex(row, ListView.Contain); return }
        const h = isTable ? 118 : grid.cellHeight   // a table row may have a group bar on it
        const y = sec.y + bodyY + (isTable ? row * 96 : Math.floor(cell / view.columns) * h)
        if (y < feed.contentY) feed.contentY = y
        else if (y + h > feed.contentY + feed.height) feed.contentY = Math.min(y, y + h + 10 - feed.height)
        grid.sync()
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
            }
            ToolButtonPP {
                id: destBtn
                objectName: sec.active ? "destination" : ""
                property bool ann: Screens.isAnnouncement(sec.path)
                Connections { target: DocStore; function onDocumentChanged() { destBtn.ann = Screens.isAnnouncement(sec.path) } }
                Connections { target: sec; function onPathChanged() { destBtn.ann = Screens.isAnnouncement(sec.path) } }
                iconName: "target"; showLabel: false; implicitWidth: 30; tint: ann ? Theme.announce : Theme.text
                ToolTip.text: qsTr("Destination: %1").arg(ann ? qsTr("Announcements") : qsTr("Presentation"))
                onClicked: { sec.activate(); destMenu.popup() }
                Menu {
                    id: destMenu
                    MenuItem { text: qsTr("Presentation"); onTriggered: Screens.setDestination(sec.path, false) }
                    MenuItem { text: qsTr("Announcements"); onTriggered: Screens.setDestination(sec.path, true) }
                }
            }
            ToolButtonPP { iconName: "transition"; showLabel: false; implicitWidth: 30; tint: Theme.live; ToolTip.text: qsTr("Transition"); onClicked: { sec.activate(); Screens.openWindow("transitions:presentation") } }
            ToolButtonPP { iconName: "arrangement"; showLabel: false; implicitWidth: 30; active: strip.visible; onClicked: { sec.activate(); sec.view.stripFor = strip.visible ? "" : sec.key } ToolTip.text: qsTr("Arrangements") }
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
        cacheBuffer: sec.feed ? 0 : 320
        clip: !sec.feed
        // Slides by Group: each group starts a new row; -1 cells are the padding
        model: sec.grouped ? sec.cells : slides
        leftMargin: 10; topMargin: sec.feed ? 0 : 10; rightMargin: 10
        readonly property real tileW: Math.max(20, Math.floor((width - 20) / sec.view.columns))
        cellWidth: tileW
        cellHeight: (tileW - 10) * 9 / 16 + 20 + 10
        ScrollBar.vertical: ScrollBar { visible: !sec.feed }
        delegate: SlideTile {
            id: tileCell
            required property int index
            required property var model
            readonly property int row: sec.grouped ? (sec.cells[index] ?? -1) : index
            readonly property var m: !sec.grouped ? model : row >= 0 && slides.count >= 0 ? slides.get(row) : ({})
            visible: row >= 0
            width: grid.cellWidth - 10
            height: grid.cellHeight - 10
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
            selected: sec.active && sec.view.rows.indexOf(row) >= 0
            onClicked: (e) => sec.hit(row, tileCell.cue, e)
            onDoubleClicked: { sec.activate(); sec.view.editSlide(tileCell.cue) }
            DropArea {   // media or a video input dragged from the Media Bin becomes an action of the slide
                anchors.fill: parent
                onDropped: (d) => {
                    if (d.formats.indexOf("application/x-openpresenter-media") >= 0) MediaPlaylists.addToSlide(sec.path, tileCell.cue, Number(d.getDataAsString("application/x-openpresenter-media")))
                    else if (d.formats.indexOf("application/x-openpresenter-input") >= 0) LiveVideo.addToSlide(sec.path, tileCell.cue, d.getDataAsString("application/x-openpresenter-input"))
                    else if (d.formats.indexOf("application/x-openpresenter-action") >= 0) { sec.activate(); sec.view.addAction(d.getDataAsString("application/x-openpresenter-action"), tileCell.cue) }
                    else d.accepted = false
                }
                Rectangle { anchors.fill: parent; radius: 3; color: "transparent"; border.color: Theme.media; border.width: parent.containsDrag ? 3 : 0 }
            }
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
        cacheBuffer: sec.feed ? 0 : 320
        clip: !sec.feed
        model: sec.isTable ? slides : null
        ScrollBar.vertical: ScrollBar { visible: !sec.feed }
        // U1: a label row at the top of each group, on the group colour (Slides by Group, on by default here)
        section.property: sec.view.opt("table", "byGroup", true) ? "groupId" : ""
        section.delegate: Rectangle {
            id: bar2
            required property string section
            readonly property var g: { if (slides.count < 0) return undefined; return slides.groups.find(x => x.uuid === bar2.section) }
            objectName: "tableGroupHeader"
            width: table.width; height: g ? 22 : 0
            visible: !!g
            color: g ? g.color : "transparent"
            readonly property color ink: (color.r * 0.299 + color.g * 0.587 + color.b * 0.114) > 0.6 ? "black" : "white"
            Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: bar2.g ? bar2.g.name : ""; textFormat: Text.PlainText; color: bar2.ink; font.family: Theme.font; font.pixelSize: 12; font.bold: true }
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
            border.color: sec.live && App.liveRow === index ? Theme.live : picked ? Theme.select : "transparent"
            border.width: 2
            Rectangle { width: 6; height: parent.height; color: trow.model.groupColor }
            Rectangle { visible: trow.picked; anchors.fill: parent; color: Theme.select; opacity: 0.18 }
            Column {
                id: num
                x: 12; y: 8; width: 34
                Text { objectName: "tableNumber"; text: trow.model.number; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.body; font.bold: true }
                Text { objectName: "tableLabel"; width: parent.width; text: trow.model.label; textFormat: Text.PlainText; visible: text.length > 0; color: trow.model.labelColor || Theme.textDim; font.pixelSize: Theme.tiny; wrapMode: Text.Wrap }
            }
            Rectangle {
                id: thumbBox
                anchors { left: num.right; top: parent.top; bottom: parent.bottom; margins: 4 }
                width: (height - 4) * 16 / 9 + 4
                color: sec.view.thumbBg.a > 0 ? sec.view.thumbBg : "transparent"
                SlideView { anchors.fill: parent; anchors.margins: 2; path: sec.path; cue: trow.model.cue }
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
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: (e) => sec.hit(trow.index, trow.model.cue, e)
                onDoubleClicked: (e) => { if (e.button === Qt.LeftButton && !(e.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) { sec.activate(); sec.view.editSlide(trow.model.cue) } }
            }
        }
    }
}
