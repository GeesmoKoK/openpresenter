import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// Presentation header + slide view (Grid / Table / Easy) + footer (SPEC §1.4, §1.5).
Rectangle {
    id: root
    property string path: App.selectedPath
    property string viewMode: "grid"
    property int columns: 4
    property int selectedRow: -1
    property bool timelineOpen: false
    signal editSlide(int cue)
    property bool showActions: Prefs.value("show/actionIcons", true)
    property int easySize: Prefs.value("show/easySize", 18)
    // "…" view options, "<view>.<key>" (grid.bg, grid.byGroup, table.bg, table.font, easy.color…), saved in settings
    property var viewOpts: Prefs.value("show/viewOptions", {}) || {}
    function opt(view, key, def) { const v = viewOpts[view + "." + key]; return v === undefined || v === "" ? def : v }
    function setOpt(view, key, v) { const o = Object.assign({}, viewOpts); o[view + "." + key] = v; viewOpts = o; Prefs.setValue("show/viewOptions", o) }
    function pickColor(view, key, current) { colorDialog.view = view; colorDialog.key = key; colorDialog.selectedColor = current; colorDialog.open() }
    readonly property color thumbBg: opt("grid", "bg", "transparent")
    color: viewMode !== "table" && thumbBg.a > 0 ? thumbBg : Theme.window
    readonly property bool groupedGrid: viewMode !== "table" && opt(viewMode, "byGroup", false)
    // Slides by Group in Grid/Easy: the grid cells, slide rows with -1 padding so each group starts a new row
    readonly property var cells: {
        if (slides.count < 0 || !groupedGrid) return []
        const out = []
        let prev
        for (let r = 0; r < slides.count; ++r) {
            const g = slides.get(r).groupId
            if (r > 0 && g !== prev) while (out.length % columns) out.push(-1)
            out.push(r); prev = g
        }
        return out
    }
    readonly property int currentCue: { if (slides.count < 0) return -1; return slides.cueAt(selectedRow) }
    onPathChanged: selectedRow = -1

    // Slide edits go through the editor's undo stack, so Ctrl+Z works in Show mode too.
    function slideOp(f) { EditorOps.beginSlideOp(); const c = f(); EditorOps.endSlideOp(); if (c >= 0) selectedRow = slides.rowOfCue(c) }
    function command(c) {
        const cue = currentCue
        if (c === "undo") EditorOps.undo()
        else if (c === "redo") EditorOps.redo()
        else if (c === "paste" && path) slideOp(() => SlideOps.pasteSlide(path, cue))
        else if (cue < 0) return
        else if (c === "copy") SlideOps.copySlide(path, cue)
        else if (c === "cut") { SlideOps.copySlide(path, cue); slideOp(() => { SlideOps.deleteSlide(path, cue); return -1 }) }
        else if (c === "duplicate") slideOp(() => SlideOps.duplicateSlide(path, cue))
        else if (c === "delete") slideOp(() => { SlideOps.deleteSlide(path, cue); return -1 })
        else if (c === "deselect") selectedRow = -1
    }
    function openActions(cue) { slideActions.path = root.path; slideActions.cue = cue; slideActions.show(); slideActions.raise() }
    // Action Palette: the new action still needs its target, so its editor opens
    function addAction(type, cue) { if (cue === undefined) cue = currentCue; if (cue < 0) return; Actions.addToSlide(root.path, cue, type); openActions(cue) }
    function moveSelection(d) {
        selectedRow = Math.max(0, Math.min(slides.count - 1, selectedRow + d))
        grid.positionViewAtIndex(groupedGrid ? cells.indexOf(selectedRow) : selectedRow, GridView.Contain); table.positionViewAtIndex(selectedRow, ListView.Contain)
    }
    readonly property var groupChoices: {
        if (slides.count < 0) return undefined
        const global = Prefs.groups, names = global.map(g => g.name.toLowerCase())
        return global.concat(slides.groups.filter(g => names.indexOf(g.name.toLowerCase()) < 0))
    }
    // Other…: a new name is also saved in Settings ▸ Groups for later use, like ProPresenter does
    function assignOtherGroup(cue, name) {
        name = name.trim()
        if (!name) return
        let g = Prefs.groups.find(x => x.name.toLowerCase() === name.toLowerCase())
        if (!g) { g = { uuid: "", name: name, color: "#3E90DF", hotKey: "" }; Prefs.groups = Prefs.groups.concat([g]); g = Prefs.groups.find(x => x.name === name) || g }
        slideOp(() => { SlideOps.assignGroup(path, cue, g); return -1 })
    }
    function triggerSelected() { if (currentCue >= 0) App.trigger(path, currentCue, selectedRow) }

    SlidesModel { id: slides; path: root.path }
    // a playlist item's arrangement overrides the document's selected one
    Connections {
        target: App
        function onSelectionChanged() {
            Qt.callLater(() => {
                const it = App.selectedItem >= 0 ? App.playlistItems[App.selectedItem] : null
                if (it && it.arrangement && it.path === root.path) slides.arrangement = it.arrangement
            })
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // header
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.headerHeight
            color: Theme.toolbar
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 6
                spacing: 8
                Text {
                    text: root.path ? DocStore.name(root.path) : ""
                    color: Theme.text; font.family: Theme.font; font.pixelSize: 13; font.weight: Font.DemiBold
                    elide: Text.ElideRight; Layout.fillWidth: true
                }
                Text {
                    visible: slides.arrangement !== ""
                    text: arrangementBar.arrangementName
                    color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.small
                }
                ToolButtonPP {
                    id: destBtn
                    objectName: "destination"
                    property bool ann: Screens.isAnnouncement(root.path)
                    Connections { target: DocStore; function onDocumentChanged() { destBtn.ann = Screens.isAnnouncement(root.path) } }
                    Connections { target: root; function onPathChanged() { destBtn.ann = Screens.isAnnouncement(root.path) } }
                    iconName: "target"; showLabel: false; implicitWidth: 30; tint: ann ? Theme.announce : Theme.text
                    ToolTip.text: qsTr("Destination: %1").arg(ann ? qsTr("Announcements") : qsTr("Presentation"))
                    onClicked: destMenu.popup()
                    Menu {
                        id: destMenu
                        MenuItem { text: qsTr("Presentation"); onTriggered: Screens.setDestination(root.path, false) }
                        MenuItem { text: qsTr("Announcements"); onTriggered: Screens.setDestination(root.path, true) }
                    }
                }
                ToolButtonPP { iconName: "transition"; showLabel: false; implicitWidth: 30; tint: Theme.live; ToolTip.text: qsTr("Transition"); onClicked: Screens.openWindow("transitions:presentation") }
                ToolButtonPP { iconName: "arrangement"; showLabel: false; implicitWidth: 30; active: arrangementBar.visible; onClicked: arrangementBar.visible = !arrangementBar.visible; ToolTip.text: qsTr("Arrangements") }
                ToolButtonPP { iconName: "timeline"; showLabel: false; implicitWidth: 30; objectName: "timelineButton"; active: root.timelineOpen; ToolTip.text: qsTr("Timeline"); onClicked: root.timelineOpen = !root.timelineOpen }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
        }

        // arrangement strip (ArrangementStrip.qml: menu, manager, drag group tokens)
        ArrangementStrip {
            id: arrangementBar
            visible: false
            Layout.fillWidth: true
            slides: slides
            path: root.path
        }

        // slides
        GridView {
            id: grid
            objectName: "slideGrid"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            visible: root.viewMode !== "table"
            // Slides by Group: each group starts a new row; -1 cells are the padding
            model: root.groupedGrid ? root.cells : slides
            leftMargin: 10; topMargin: 10; rightMargin: 10
            readonly property real tileW: Math.floor((width - 20) / root.columns)
            cellWidth: tileW
            cellHeight: (tileW - 10) * 9 / 16 + 20 + 10
            ScrollBar.vertical: ScrollBar {}
            delegate: SlideTile {
                id: tileCell
                required property int index
                required property var model
                readonly property int row: root.groupedGrid ? (root.cells[index] ?? -1) : index
                readonly property var m: !root.groupedGrid ? model : row >= 0 && slides.count >= 0 ? slides.get(row) : ({})
                visible: row >= 0
                width: grid.cellWidth - 10
                height: grid.cellHeight - 10
                path: root.path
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
                easy: root.viewMode === "easy" || KeyMap.peek
                easySize: root.easySize
                easyFont: root.opt("easy", "font", Theme.font)
                easyColor: root.opt("easy", "color", Theme.text)
                easyBold: root.opt("easy", "bold", false)
                easyItalic: root.opt("easy", "italic", false)
                easyAlign: root.opt("easy", "align", 1)
                easyTruncate: root.opt("easy", "truncate", "end")
                showActions: root.showActions
                enabled: m.enabled ?? true
                live: App.livePath === root.path && App.liveRow === row
                selected: root.selectedRow === row
                onClicked: (e) => {
                    root.selectedRow = row
                    if (e.button === Qt.LeftButton) App.trigger(root.path, tileCell.cue, row)
                    else { ctx.cue = tileCell.cue; ctx.popup() }
                }
                onDoubleClicked: root.editSlide(tileCell.cue)
                DropArea {   // media or a video input dragged from the Media Bin becomes an action of the slide
                    anchors.fill: parent
                    onDropped: (d) => {
                        if (d.formats.indexOf("application/x-openpresenter-media") >= 0) MediaPlaylists.addToSlide(root.path, tileCell.cue, Number(d.getDataAsString("application/x-openpresenter-media")))
                        else if (d.formats.indexOf("application/x-openpresenter-input") >= 0) LiveVideo.addToSlide(root.path, tileCell.cue, d.getDataAsString("application/x-openpresenter-input"))
                        else if (d.formats.indexOf("application/x-openpresenter-action") >= 0) root.addAction(d.getDataAsString("application/x-openpresenter-action"), tileCell.cue)
                        else d.accepted = false
                    }
                    Rectangle { anchors.fill: parent; radius: 3; color: "transparent"; border.color: Theme.media; border.width: parent.containsDrag ? 3 : 0 }
                }
            }
        }

        ListView {
            id: table
            objectName: "slideTable"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.viewMode === "table"
            clip: true
            model: slides
            ScrollBar.vertical: ScrollBar {}
            // U1: a label row at the top of each group, on the group colour (Slides by Group, on by default here)
            section.property: root.opt("table", "byGroup", true) ? "groupId" : ""
            section.delegate: Rectangle {
                id: sec
                required property string section
                readonly property var g: { if (slides.count < 0) return undefined; return slides.groups.find(x => x.uuid === sec.section) }
                objectName: "tableGroupHeader"
                width: table.width; height: g ? 22 : 0
                visible: !!g
                color: g ? g.color : "transparent"
                readonly property color ink: (color.r * 0.299 + color.g * 0.587 + color.b * 0.114) > 0.6 ? "black" : "white"
                Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: sec.g ? sec.g.name : ""; color: sec.ink; font.family: Theme.font; font.pixelSize: 12; font.bold: true }
            }
            delegate: Rectangle {
                id: trow
                required property int index
                required property var model
                width: table.width; height: 96
                readonly property color base: root.opt("table", "bg", "transparent")
                color: base.a > 0 ? (index % 2 ? Qt.darker(base, 1.08) : base) : index % 2 ? Theme.panel : Theme.panelAlt
                border.color: App.livePath === root.path && App.liveRow === index ? Theme.live : root.selectedRow === index ? Theme.select : "transparent"
                border.width: 2
                Rectangle { width: 6; height: parent.height; color: trow.model.groupColor }
                Column {
                    id: num
                    x: 12; y: 8; width: 34
                    Text { objectName: "tableNumber"; text: trow.model.number; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.body; font.bold: true }
                    Text { objectName: "tableLabel"; width: parent.width; text: trow.model.label; visible: text.length > 0; color: trow.model.labelColor || Theme.textDim; font.pixelSize: Theme.tiny; wrapMode: Text.Wrap }
                }
                Rectangle {
                    id: thumbBox
                    anchors { left: num.right; top: parent.top; bottom: parent.bottom; margins: 4 }
                    width: (height - 4) * 16 / 9 + 4
                    color: root.thumbBg.a > 0 ? root.thumbBg : "transparent"
                    SlideView { anchors.fill: parent; anchors.margins: 2; path: root.path; cue: trow.model.cue }
                }
                Text {
                    anchors { left: thumbBox.right; leftMargin: 12; right: notesText.left; top: parent.top; topMargin: 8; bottom: parent.bottom; bottomMargin: 8 }
                    readonly property string trunc: root.opt("table", "truncate", "end")
                    text: trunc === "end" ? trow.model.text : trow.model.text.replace(/\s*\n\s*/g, " / ")
                    color: root.opt("table", "color", Theme.text)
                    font.family: root.opt("table", "font", Theme.font); font.pixelSize: root.opt("table", "size", Theme.body)
                    font.bold: root.opt("table", "bold", false); font.italic: root.opt("table", "italic", false)
                    horizontalAlignment: [Text.AlignLeft, Text.AlignHCenter, Text.AlignRight][root.opt("table", "align", 0)]
                    wrapMode: trunc === "end" ? Text.Wrap : Text.NoWrap
                    elide: ({ start: Text.ElideLeft, middle: Text.ElideMiddle, end: Text.ElideRight })[trunc]
                }
                Text {
                    id: notesText
                    width: parent.width * 0.25
                    anchors { right: parent.right; rightMargin: 10; top: parent.top; topMargin: 8; bottom: parent.bottom }
                    text: trow.model.notes; color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.small
                    wrapMode: Text.Wrap; elide: Text.ElideRight
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (e) => {
                        root.selectedRow = trow.index
                        if (e.button === Qt.LeftButton) App.trigger(root.path, trow.model.cue, trow.index)
                        else { ctx.cue = trow.model.cue; ctx.popup() }
                    }
                    onDoubleClicked: root.editSlide(trow.model.cue)
                }
            }
        }
        TimelinePanel { Layout.fillWidth: true; Layout.preferredHeight: 190; visible: root.timelineOpen && root.path.length > 0; path: root.path; slides: slides }

        // footer
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.footerHeight
            color: Theme.toolbar
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.separator }
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 8
                spacing: 4
                ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 28; implicitHeight: 24; enabled: root.path.length > 0
                    onClicked: root.slideOp(() => SlideOps.addSlide(root.path, "", root.currentCue)); ToolTip.text: qsTr("New Slide") }
                TransitionButton { objectName: "slideTransition"; which: "slide" }
                Text { text: Transitions.slide.name || ""; color: Theme.textDim; font.pixelSize: Theme.small }
                Item { Layout.fillWidth: true }
                ToolButtonPP { objectName: "viewGrid"; iconName: "grid"; showLabel: false; implicitWidth: 28; implicitHeight: 24; active: root.viewMode === "grid"; onClicked: root.viewMode = "grid" }
                ToolButtonPP { objectName: "viewTable"; iconName: "list"; showLabel: false; implicitWidth: 28; implicitHeight: 24; active: root.viewMode === "table"; onClicked: root.viewMode = "table" }
                ToolButtonPP { objectName: "viewEasy"; iconName: "easy"; showLabel: false; implicitWidth: 28; implicitHeight: 24; active: root.viewMode === "easy"; onClicked: root.viewMode = "easy" }
                ToolButtonPP { objectName: "viewOptions"; iconName: "dots"; showLabel: false; implicitWidth: 28; implicitHeight: 24; ToolTip.text: qsTr("View Options"); onClicked: viewMenu.popup() }
                Slider {
                    objectName: "zoomSlider"
                    implicitWidth: 110
                    from: 12; to: 2; stepSize: 1
                    value: root.columns
                    onMoved: root.columns = value
                }
            }
        }
    }

    Menu {
        id: ctx
        property int cue: -1
        MenuItem { text: qsTr("Edit Slide"); onTriggered: root.editSlide(ctx.cue) }
        MenuSeparator {}
        MenuItem { text: qsTr("Cut"); onTriggered: root.command("cut") }
        MenuItem { text: qsTr("Copy"); onTriggered: root.command("copy") }
        MenuItem { text: qsTr("Paste"); onTriggered: root.command("paste") }
        MenuItem { text: qsTr("Duplicate"); onTriggered: root.command("duplicate") }
        MenuItem { text: qsTr("Delete"); onTriggered: root.command("delete") }
        MenuSeparator {}
        Menu {
            title: qsTr("Group")
            // Settings ▸ Groups first, then this file's own groups, then Other… (SPEC §1.5)
            Repeater {
                model: root.groupChoices
                MenuItem {
                    text: modelData.name.replace(/&/g, "&&")
                    swatch: modelData.color
                    onTriggered: root.slideOp(() => { SlideOps.assignGroup(root.path, ctx.cue, modelData); return -1 })
                }
            }
            MenuSeparator {}
            MenuItem { text: qsTr("Other…"); onTriggered: newGroup.open() }
        }
        Menu {
            title: qsTr("Label")
            MenuItem { text: qsTr("None"); onTriggered: root.slideOp(() => { SlideOps.setLabel(root.path, ctx.cue, "", "transparent"); return -1 }) }
            Repeater { model: Prefs.labels; MenuItem { text: modelData.name.replace(/&/g, "&&"); swatch: modelData.color; onTriggered: root.slideOp(() => { SlideOps.setLabel(root.path, ctx.cue, modelData.name, modelData.color); return -1 }) } }
            MenuSeparator {}
            MenuItem { text: qsTr("Edit Labels…"); onTriggered: settingsWindow.openTab("labels") }
        }
        Menu {
            id: themeMenu
            title: qsTr("Theme")
            enabled: Themes.themes.length > 0
            Instantiator {   // a Repeater cannot create submenus
                model: Themes.themes
                onObjectAdded: (i, m) => themeMenu.insertMenu(i, m)
                onObjectRemoved: (i, m) => themeMenu.removeMenu(m)
                delegate: Menu {
                    id: oneTheme
                    required property var modelData
                    title: modelData.name
                    Repeater {
                        model: oneTheme.modelData.slides
                        MenuItem { required property var modelData; required property int index; text: modelData || qsTr("Slide %1").arg(index + 1)
                                   onTriggered: root.slideOp(() => { Themes.apply(root.path, ctx.cue, oneTheme.modelData.path, index, false); return -1 }) }
                    }
                }
            }
        }
        MenuItem { text: qsTr("Hot Key…"); onTriggered: hotKeys.ask(qsTr("Slide %1").arg(slides.rowOfCue(ctx.cue) + 1), slides.ownHotKey(ctx.cue), (k) => root.slideOp(() => { SlideOps.setHotKey(root.path, ctx.cue, k); return -1 })) }
        MenuItem { text: qsTr("Actions && Go to Next Timer…"); onTriggered: root.openActions(ctx.cue) }
        MenuItem { text: qsTr("Transition…"); onTriggered: Screens.openWindow("transitions:cue:" + ctx.cue) }
        MenuItem { text: qsTr("Media Inspector…"); enabled: ctx.cue >= 0 && ctx.opened && MediaPlaylists.slideMedia(root.path, ctx.cue).uuid !== undefined; onTriggered: Screens.openWindow("mediaInspector:" + ctx.cue) }
        MenuItem { text: qsTr("Enable / Disable Slide"); onTriggered: SlideOps.toggleEnabled(root.path, ctx.cue) }
        MenuItem { text: qsTr("Copy Text"); onTriggered: SlideOps.copyText(root.path, ctx.cue) }
    }

    Dialog {
        id: newGroup
        title: qsTr("Other Group")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: groupName; placeholderText: qsTr("Name"); width: 220 }
        onAccepted: { root.assignOtherGroup(ctx.cue, groupName.text); groupName.text = "" }
    }

    // "…" options (SPEC §1.5): per view, saved in settings
    Menu {
        id: viewMenu
        objectName: "viewMenu"
        readonly property string v: root.viewMode
        readonly property bool textOpts: v !== "grid"
        MenuItem { text: qsTr("Slides by Group"); checkable: true; checked: root.opt(viewMenu.v, "byGroup", viewMenu.v === "table"); onTriggered: root.setOpt(viewMenu.v, "byGroup", checked) }
        MenuItem { text: qsTr("Show Action Icons"); checkable: true; checked: root.showActions; onTriggered: { root.showActions = checked; Prefs.setValue("show/actionIcons", checked) } }
        MenuSeparator {}
        MenuItem { text: qsTr("Thumbnail Background Color…"); swatch: root.thumbBg; onTriggered: root.pickColor("grid", "bg", root.thumbBg.a > 0 ? root.thumbBg : Theme.window) }
        MenuItem { text: qsTr("Table Background Color…"); visible: viewMenu.v === "table"; height: visible ? implicitHeight : 0; swatch: root.opt("table", "bg", "transparent"); onTriggered: root.pickColor("table", "bg", root.opt("table", "bg", Theme.panel)) }
        MenuItem { text: qsTr("Reset Background Colors"); onTriggered: { root.setOpt("grid", "bg", ""); root.setOpt("table", "bg", "") } }
        MenuSeparator { visible: viewMenu.textOpts; height: visible ? implicitHeight : 0 }
        MenuItem { text: qsTr("Font…"); visible: viewMenu.textOpts; height: visible ? implicitHeight : 0; onTriggered: { fontDialog.view = viewMenu.v; fontDialog.family = root.opt(viewMenu.v, "font", Theme.font); fontDialog.open() } }
        Menu {
            title: viewMenu.v === "easy" ? qsTr("Easy View Text Size") : qsTr("Size")
            enabled: viewMenu.textOpts
            Repeater {
                model: [10, 12, 15, 18, 24, 32]
                MenuItem {
                    required property int modelData
                    text: modelData; checkable: true
                    checked: (viewMenu.v === "easy" ? root.easySize : root.opt("table", "size", Theme.body)) === modelData
                    onTriggered: { if (viewMenu.v === "easy") { root.easySize = modelData; Prefs.setValue("show/easySize", modelData) } else root.setOpt("table", "size", modelData) }
                }
            }
        }
        MenuItem { text: qsTr("Color…"); visible: viewMenu.textOpts; height: visible ? implicitHeight : 0; swatch: root.opt(viewMenu.v, "color", Theme.text); onTriggered: root.pickColor(viewMenu.v, "color", root.opt(viewMenu.v, "color", Theme.text)) }
        Menu {
            title: qsTr("Style")
            enabled: viewMenu.textOpts
            MenuItem { text: qsTr("Bold"); checkable: true; checked: root.opt(viewMenu.v, "bold", false); onTriggered: root.setOpt(viewMenu.v, "bold", checked) }
            MenuItem { text: qsTr("Italic"); checkable: true; checked: root.opt(viewMenu.v, "italic", false); onTriggered: root.setOpt(viewMenu.v, "italic", checked) }
        }
        Menu {
            title: qsTr("Alignment")
            enabled: viewMenu.textOpts
            Repeater {
                model: [qsTr("Left"), qsTr("Center"), qsTr("Right")]
                MenuItem { required property int index; required property string modelData; text: modelData; checkable: true
                           checked: root.opt(viewMenu.v, "align", viewMenu.v === "easy" ? 1 : 0) === index; onTriggered: root.setOpt(viewMenu.v, "align", index) }
            }
        }
        Menu {
            title: qsTr("Truncate")
            enabled: viewMenu.textOpts
            Repeater {
                model: [["start", qsTr("Beginning")], ["middle", qsTr("Middle")], ["end", qsTr("End")]]
                MenuItem { required property var modelData; text: modelData[1]; checkable: true
                           checked: root.opt(viewMenu.v, "truncate", "end") === modelData[0]; onTriggered: root.setOpt(viewMenu.v, "truncate", modelData[0]) }
            }
        }
    }
    ColorDialog {
        id: colorDialog
        property string view
        property string key
        onAccepted: root.setOpt(view, key, selectedColor.toString())
    }
    Dialog {
        id: fontDialog
        property string view
        property string family
        title: qsTr("Font")
        anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        ComboBox { id: fontBox; width: 260; model: Qt.fontFamilies(); currentIndex: model.indexOf(fontDialog.family) }
        onAccepted: if (fontBox.currentIndex >= 0) root.setOpt(view, "font", fontBox.model[fontBox.currentIndex])
    }
    ActionsSlideWindow { id: slideActions; objectName: "slideActions" }
}
