import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// Slide view (Grid / Table / Easy) + footer (SPEC §1.4, §1.5): the selected presentation, or with
// View ▸ Continuous Playlist every item of the playlist, one SlideSection each.
Rectangle {
    id: root
    property string path: App.selectedPath
    property string viewMode: "grid"
    property int columns: 4
    Settings { category: "slideView"; property alias mode: root.viewMode; property alias columns: root.columns }
    property bool continuous: Prefs.value("show/continuousPlaylist", true)
    property bool playlistShown: true      // the sidebar is on a playlist, not on a library
    readonly property var items: App.playlistItems
    readonly property var item: App.selectedItem >= 0 ? items[App.selectedItem] || null : null
    readonly property bool feeding: continuous && playlistShown && App.playlistView && items.length > 0
    property bool quiet: false             // the selection moves by a click in the slide view: it is in sight already
    property string stripFor: ""           // section with its arrangement strip open
    // Selection of the selected presentation, in play order: selectedRow is the last one clicked, where a range starts
    property int selectedRow: -1
    property var rows: []
    onSelectedRowChanged: if (selectedRow < 0) rows = []; else if (rows.indexOf(selectedRow) < 0) rows = [selectedRow]
    readonly property var selectedCues: {
        if (slides.count < 0) return []
        const out = []
        for (const r of rows.slice().sort((a, b) => a - b)) { const c = slides.cueAt(r); if (c >= 0 && out.indexOf(c) < 0) out.push(c) }
        return out
    }
    function select(list, row) { rows = list; selectedRow = row }
    function pick(row, modifiers) {
        const ctrl = modifiers & Qt.ControlModifier
        if ((modifiers & Qt.ShiftModifier) && selectedRow >= 0) {
            const out = ctrl ? rows.slice() : []
            for (let r = Math.min(row, selectedRow); r <= Math.max(row, selectedRow); ++r) if (out.indexOf(r) < 0) out.push(r)
            rows = out
        } else if (ctrl && rows.indexOf(row) >= 0) {
            const out = rows.filter(r => r !== row)
            select(out, out.length ? out[out.length - 1] : -1)
        } else select(ctrl ? rows.concat([row]) : [row], row)
    }
    // slides a menu command is for: the whole selection when the slide is part of it
    function targets(cue) { return selectedCues.indexOf(cue) >= 0 ? selectedCues : [cue] }
    function arrangementOf(it) { return it && it.kind === "presentation" ? it.arrangement || "-" : "" }
    readonly property string itemKey: path + "#" + App.selectedItem
    onItemKeyChanged: selectedRow = -1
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
    color: viewMode !== "table" && thumbBg.a > 0 ? thumbBg : Theme.panel
    readonly property bool groupedGrid: viewMode !== "table" && opt(viewMode, "byGroup", false)
    readonly property int currentCue: { if (slides.count < 0) return -1; return slides.cueAt(selectedRow) }

    // with nothing selected: after the last slide of the view, which is not always the last one of the song
    readonly property int insertAfter: currentCue >= 0 ? currentCue : slides.count > 0 ? slides.cueAt(slides.count - 1) : -1
    function addSlide() { slideOp(() => [SlideOps.addSlide(path, "", insertAfter)]) }

    // Slide edits go through the editor's undo stack, so Ctrl+Z works in Show mode too. f may return the cues to select.
    function slideOp(f) {
        if (!path) return
        const before = selectedCues
        let c
        EditorOps.beginSlideOp(path)
        try { c = f() } finally { EditorOps.endSlideOp() }
        if (!c && String(before) === String(selectedCues)) return
        const r = (c || before).map(x => slides.rowOfCue(x)).filter(x => x >= 0)
        select(r, r.length ? r[0] : -1)
    }
    function command(c) {
        const cues = selectedCues, last = cues.length ? cues[cues.length - 1] : -1
        if (c === "undo") EditorOps.undo(path)
        else if (c === "redo") EditorOps.redo(path)
        else if (c === "selectAll") { if (slides.count) select(Array.from({ length: slides.count }, (_, i) => i), Math.max(0, selectedRow)) }
        else if (c === "deselect") selectedRow = -1
        else if (c === "paste") { if (SlideOps.canPaste()) slideOp(() => SlideOps.pasteSlides(path, last < 0 ? insertAfter : last)) }
        else if (last < 0) return
        else if (c === "copy") SlideOps.copySlides(path, cues)
        else if (c === "duplicate") slideOp(() => SlideOps.duplicateSlides(path, cues))
        else if (c === "delete" || c === "cut") {
            const r = Math.min(...rows)
            if (c === "cut") SlideOps.copySlides(path, cues)
            slideOp(() => { SlideOps.deleteSlides(path, cues) })
            select(r < slides.count ? [r] : [], r < slides.count ? r : -1)
        }
    }
    function openActions(cue) { slideActions.open(root.path, cue, targets(cue)) }
    // Slide menu, Action Palette, drops from Show Controls: a new action on the slides a command on this cue is for.
    // values: what it is about ({target, targetName…}); without them, or with form, its editor opens
    function addAction(type, cue, values, form) {
        if (cue === undefined) cue = currentCue
        if (cue < 0 || !Actions.actionTypes().some(t => t.type === type)) return
        const cues = targets(cue)
        slideOp(() => { cues.forEach(c => Actions.addToSlide(root.path, c, Object.assign(Actions.newAction(type), values || {}))) })
        if (!values || form) slideActions.open(root.path, cue, cues, Actions.slideActions(root.path, cue).length - 1)
    }
    function openMenu(cue) { ctx.cue = cue; ctx.popup() }
    function section() { return feeding ? view.item.itemAtIndex(App.selectedItem) : view.item }
    function showRow(row) { if (feeding && !section()) view.item.positionViewAtIndex(App.selectedItem, ListView.Beginning); const s = section(); if (s && s.titled) s.showRow(row) }
    function finishQuickEdit() { quickEdit.close() }
    readonly property var groupChoices: {
        if (slides.count < 0) return undefined
        const global = Prefs.groups, names = global.map(g => g.name.toLowerCase())
        return global.concat(slides.groups.filter(g => g.name && names.indexOf(g.name.toLowerCase()) < 0))
    }
    // Other…: a new name is also saved in Settings ▸ Groups for later use, like ProPresenter does
    function assignOtherGroup(cue, name) {
        name = name.trim()
        if (!name) return
        let g = Prefs.groups.find(x => x.name.toLowerCase() === name.toLowerCase())
        if (!g) { g = { uuid: "", name: name, color: "#3E90DF", hotKey: "" }; Prefs.groups = Prefs.groups.concat([g]); g = Prefs.groups.find(x => x.name === name) || g }
        const cues = targets(cue)
        slideOp(() => { cues.forEach(c => SlideOps.assignGroup(path, c, g)) })
    }
    function triggerSelected() {
        const item = App.playlistItems[App.selectedItem]
        if (currentCue >= 0) App.trigger(path, currentCue, selectedRow)
        else if (item && item.kind === "cue" && !item.missing) App.triggerItem(App.selectedItem)
    }

    function triggerNumber(n) {   // typed slide number + Enter; a number without a slide does nothing
        const cue = slides.cueAt(n - 1)
        if (cue < 0) return
        select([n - 1], n - 1); showRow(n - 1)
        App.trigger(path, cue, n - 1)
    }

    SlidesModel {
        id: slides
        path: root.path; itemArrangement: root.arrangementOf(root.item)
        onContentChanged: {   // the same slides stay selected when others come, go or move
            if (root.selectedRow < 0) return
            const list = followed(root.rows), at = followed([root.selectedRow])
            if (String(list) !== String(root.rows) || at[0] !== root.selectedRow) root.select(list, at.length ? at[0] : list.length ? list[list.length - 1] : -1)
        }
    }
    Connections {   // media dropped between slides
        target: MediaPlaylists
        function onSlidesAdded(path, cues) {
            if (path !== root.path) return
            const r = cues.map(c => slides.rowOfCue(c)).filter(x => x >= 0)
            if (r.length) root.select(r, r[0])
        }
    }

    readonly property int inset: footer.glass ? footer.height : 0   // the end of the slide view that is under the footer
    ColumnLayout {
        anchors.fill: parent
        anchors.bottomMargin: footer.glass ? 0 : footer.height
        spacing: 0

        SplitView {
            id: split
            Layout.fillWidth: true; Layout.fillHeight: true
            orientation: Qt.Vertical
            handle: SplitBar {}
            Loader {
                id: view
                SplitView.fillHeight: true; SplitView.minimumHeight: 60
                sourceComponent: root.feeding ? feed : single
            }
            TimelinePanel { SplitView.preferredHeight: Math.max(110, Math.min(190, split.height * 0.42)); SplitView.minimumHeight: 110; visible: root.timelineOpen && root.path.length > 0; path: root.path; slides: slides }
        }
    }
    GlassBar {
        id: footer
        objectName: "slideFooter"
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        under: view
        glass: !root.timelineOpen || !root.path.length
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 8
            spacing: 4
            ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 28; implicitHeight: 24; enabled: root.path.length > 0
                onClicked: root.addSlide(); ToolTip.text: qsTr("New Slide") }
            TransitionButton { objectName: "slideTransition"; which: "slide" }
            Text { textFormat: Text.PlainText; text: Transitions.slide.name || ""; color: Theme.textDim; font.pixelSize: Theme.small }
            Item { Layout.fillWidth: true }
            Text { textFormat: Text.PlainText; objectName: "typedNumber"; visible: KeyMap.number !== ""; text: qsTr("Go to slide %1 ↵").arg(KeyMap.number); color: Theme.live; font.pixelSize: Theme.body; font.bold: true }
            Text { textFormat: Text.PlainText; objectName: "selectionCount"; visible: root.rows.length > 1; text: qsTr("%1 slides selected").arg(root.rows.length); color: Theme.textDim; font.pixelSize: Theme.small }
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

    Component {
        id: single
        SlideSection { view: root; item: root.item; itemIndex: root.item ? App.selectedItem : -1 }
    }
    Component {
        id: feed
        ListView {
            id: list
            objectName: "playlistFeed"
            acceptedButtons: Qt.NoButton   // a finger scrolls, the mouse drags slides
            clip: true
            ScrollBar.vertical: ScrollBar {}
            boundsBehavior: Flickable.StopAtBounds
            bottomMargin: root.inset
            property string playlist: App.currentPlaylist
            // a number, not the items: editing one item must not rebuild the sections or lose the place
            function load() {
                const at = playlist === App.currentPlaylist ? indexAt(1, contentY + 1) : -1
                playlist = App.currentPlaylist
                if (model !== root.items.length) { model = root.items.length; if (at > 0) positionViewAtIndex(Math.min(at, count - 1), ListView.Beginning) }
                else if (at < 0) positionViewAtBeginning()
            }
            function go() { if (root.feeding && App.selectedItem >= 0) positionViewAtIndex(App.selectedItem, ListView.Beginning) }
            Component.onCompleted: { playlist = App.currentPlaylist; load(); Qt.callLater(go) }
            Connections { target: root; function onItemsChanged() { if (root.feeding) list.load() } }
            Connections { target: App; function onSelectionChanged() { if (!root.quiet) Qt.callLater(list.go) } }
            delegate: SlideSection {
                required property int index
                width: list.width
                view: root; feed: list; itemIndex: index
                item: root.items[index] || ({ kind: "", name: "" })
            }
        }
    }

    Menu {
        id: ctx
        property int cue: -1
        readonly property var actions: { if (slides.count < 0 || cue < 0) return []; return Actions.slideActions(root.path, cue) }
        readonly property var missing: { if (slides.count < 0 || cue < 0 || !opened) return []; return MediaPlaylists.missingMedia(root.path, cue) }
        MenuItem { text: qsTr("Edit Slide"); onTriggered: root.editSlide(ctx.cue) }
        MenuItem { text: qsTr("Quick Edit…"); onTriggered: quickEdit.edit(root.path, ctx.cue) }
        MenuSeparator {}
        MenuItem { text: qsTr("Cut"); onTriggered: root.command("cut") }
        MenuItem { text: qsTr("Copy"); onTriggered: root.command("copy") }
        MenuItem { text: qsTr("Paste"); onTriggered: root.command("paste") }
        MenuItem { text: qsTr("Duplicate"); onTriggered: root.command("duplicate") }
        MenuItem { text: qsTr("Delete"); onTriggered: root.command("delete") }
        MenuSeparator {}
        Menu {
            id: groupMenu
            objectName: "slideGroupMenu"
            title: qsTr("Group")
            // Settings ▸ Groups first, then this file's own groups, then Other… (SPEC §1.5)
            MenuRows {
                menu: groupMenu; before: groupEnd
                model: root.groupChoices
                MenuItem {
                    text: modelData.name.replace(/&/g, "&&")
                    swatch: modelData.color
                    onTriggered: root.slideOp(() => { root.targets(ctx.cue).forEach(c => SlideOps.assignGroup(root.path, c, modelData)) })
                }
            }
            MenuSeparator { id: groupEnd }
            MenuItem { text: qsTr("Other…"); onTriggered: newGroup.open() }
        }
        Menu {
            id: labelMenu
            title: qsTr("Label")
            MenuItem { text: qsTr("None"); onTriggered: root.slideOp(() => { root.targets(ctx.cue).forEach(c => SlideOps.setLabel(root.path, c, "", "transparent")) }) }
            MenuRows { menu: labelMenu; before: labelEnd; model: Prefs.labels; MenuItem { text: modelData.name.replace(/&/g, "&&"); swatch: modelData.color; onTriggered: root.slideOp(() => { root.targets(ctx.cue).forEach(c => SlideOps.setLabel(root.path, c, modelData.name, modelData.color)) }) } }
            MenuSeparator { id: labelEnd }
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
                                   onTriggered: root.slideOp(() => { root.targets(ctx.cue).forEach(c => Themes.apply(root.path, c, oneTheme.modelData.path, index, false)) }) }
                    }
                }
            }
        }
        AddActionMenu { onPicked: (type, values, form) => root.addAction(type, ctx.cue, values, form) }
        Menu {
            title: qsTr("Edit Action")
            enabled: ctx.actions.length > 0
            Repeater {
                model: ctx.actions
                MenuItem { required property var modelData; required property int index; text: Actions.describe(modelData).replace(/&/g, "&&")
                           onTriggered: slideActions.open(root.path, ctx.cue, root.targets(ctx.cue), index) }
            }
        }
        Menu {
            title: qsTr("Remove Action")
            enabled: ctx.actions.length > 0
            Repeater {   // Remove All (null) is one of its rows: rows made later would go under a fixed item
                model: ctx.actions.concat([null])
                MenuItem { required property var modelData; text: modelData ? Actions.describe(modelData).replace(/&/g, "&&") : qsTr("Remove All")
                           onTriggered: { const a = modelData; root.slideOp(() => { root.targets(ctx.cue).forEach(c => a ? Actions.removeFromSlide(root.path, c, a) : Actions.setSlideActions(root.path, c, [])) }) } }
            }
        }
        MenuItem { text: qsTr("Hot Key…"); onTriggered: hotKeys.ask(qsTr("Slide %1").arg(slides.rowOfCue(ctx.cue) + 1), slides.ownHotKey(ctx.cue), (k) => root.slideOp(() => { SlideOps.setHotKey(root.path, ctx.cue, k) })) }
        MenuItem { text: qsTr("Actions && Go to Next Timer…"); onTriggered: root.openActions(ctx.cue) }
        MenuItem { text: qsTr("Transition…"); onTriggered: Screens.openWindow("transitions:cue:" + [ctx.cue].concat(root.targets(ctx.cue).filter(c => c !== ctx.cue))) }
        MenuItem { text: qsTr("Media Inspector…"); enabled: ctx.cue >= 0 && ctx.opened && MediaPlaylists.slideMedia(root.path, ctx.cue).uuid !== undefined; onTriggered: Screens.openWindow("mediaInspector:" + ctx.cue) }
        MenuItem { text: qsTr("Locate File…"); visible: ctx.missing.length > 0; height: visible ? implicitHeight : 0; onTriggered: { locate.cue = ctx.cue; locate.kind = ctx.missing[0].kind; locate.open() } }
        MenuItem { text: qsTr("Enable / Disable Slide"); onTriggered: { const on = !slides.get(slides.rowOfCue(ctx.cue)).enabled; root.slideOp(() => { root.targets(ctx.cue).forEach(c => SlideOps.setEnabled(root.path, c, on)) }) } }
        MenuItem { text: qsTr("Copy Text"); onTriggered: SlideOps.copyText(root.path, root.targets(ctx.cue)) }
    }

    FileDialog {
        id: locate
        property int cue: -1
        property string kind
        title: qsTr("Locate File")
        nameFilters: [kind === "audio" ? qsTr("Audio files (*.mp3 *.wav *.aac *.m4a *.flac *.ogg *.opus *.aif *.aiff *.wma)")
                    : kind === "video" ? qsTr("Video files (*.mp4 *.mov *.m4v *.avi *.mkv *.webm *.mpg *.mpeg *.wmv *.mts *.m2ts)")
                                       : qsTr("Pictures (*.jpg *.jpeg *.png *.gif *.bmp *.webp *.tif *.tiff *.svg)")]
        onAccepted: root.slideOp(() => { MediaPlaylists.relinkMedia(root.path, cue, selectedFile.toString()) })
    }

    Dialog {
        id: newGroup
        title: qsTr("Other Group")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: groupName; objectName: "otherGroup"; placeholderText: qsTr("Name"); implicitWidth: 220; onAccepted: newGroup.accept() }
        onOpened: groupName.forceActiveFocus()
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
    QuickEditWindow { id: quickEdit; objectName: "quickEdit" }
}
