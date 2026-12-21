import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Ambon

// Presentation header + slide view (Grid / Table / Easy) + footer (SPEC §1.4, §1.5).
Rectangle {
    id: root
    color: Theme.window
    property string path: App.selectedPath
    property string viewMode: "grid"
    property int columns: 4
    property int selectedRow: -1
    property bool timelineOpen: false
    signal editSlide(int cue)
    property bool showActions: Prefs.value("show/actionIcons", true)
    property int easySize: Prefs.value("show/easySize", 18)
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
        grid.positionViewAtIndex(selectedRow, GridView.Contain); table.positionViewAtIndex(selectedRow, ListView.Contain)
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
            model: slides
            leftMargin: 10; topMargin: 10; rightMargin: 10
            readonly property real tileW: Math.floor((width - 20) / root.columns)
            cellWidth: tileW
            cellHeight: (tileW - 10) * 9 / 16 + 20 + 10
            ScrollBar.vertical: ScrollBar {}
            delegate: SlideTile {
                width: grid.cellWidth - 10
                height: grid.cellHeight - 10
                path: root.path
                cue: model.cue
                number: model.number
                group: model.group
                groupColor: model.groupColor
                label: model.label
                labelColor: model.labelColor || "transparent"
                hotKey: model.hotKey
                actions: model.actions
                advance: model.advance
                text: model.text
                easy: root.viewMode === "easy" || KeyMap.peek
                easySize: root.easySize
                showActions: root.showActions
                enabled: model.enabled
                live: App.livePath === root.path && App.liveRow === index
                selected: root.selectedRow === index
                onClicked: (m) => {
                    root.selectedRow = index
                    if (m.button === Qt.LeftButton) App.trigger(root.path, model.cue, index)
                    else { ctx.cue = model.cue; ctx.popup() }
                }
                onDoubleClicked: root.editSlide(model.cue)
                DropArea {   // media or a video input dragged from the Media Bin becomes an action of the slide
                    anchors.fill: parent
                    onDropped: (d) => {
                        if (d.formats.indexOf("application/x-ambon-media") >= 0) MediaPlaylists.addToSlide(root.path, model.cue, Number(d.getDataAsString("application/x-ambon-media")))
                        else if (d.formats.indexOf("application/x-ambon-input") >= 0) LiveVideo.addToSlide(root.path, model.cue, d.getDataAsString("application/x-ambon-input"))
                        else if (d.formats.indexOf("application/x-ambon-action") >= 0) root.addAction(d.getDataAsString("application/x-ambon-action"), model.cue)
                        else d.accepted = false
                    }
                    Rectangle { anchors.fill: parent; radius: 3; color: "transparent"; border.color: Theme.media; border.width: parent.containsDrag ? 3 : 0 }
                }
            }
        }

        ListView {
            id: table
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.viewMode === "table"
            clip: true
            model: slides
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                width: table.width; height: 96
                color: index % 2 ? Theme.panel : Theme.panelAlt
                border.color: App.livePath === root.path && App.liveRow === index ? Theme.live : "transparent"
                border.width: 2
                Rectangle { width: 6; height: parent.height; color: model.groupColor }
                SlideView { id: tv; x: 12; y: 6; height: parent.height - 12; width: height * 16 / 9; path: root.path; cue: model.cue }
                Text {
                    anchors { left: tv.right; leftMargin: 12; right: notesText.left; top: parent.top; topMargin: 8; bottom: parent.bottom }
                    text: model.text; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.body
                    wrapMode: Text.Wrap; elide: Text.ElideRight
                }
                Text {
                    id: notesText
                    width: parent.width * 0.25
                    anchors { right: parent.right; rightMargin: 10; top: parent.top; topMargin: 8; bottom: parent.bottom }
                    text: model.notes; color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.small
                    wrapMode: Text.Wrap; elide: Text.ElideRight
                }
                MouseArea { anchors.fill: parent; onClicked: { root.selectedRow = index; App.trigger(root.path, model.cue, index) } onDoubleClicked: root.editSlide(model.cue) }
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
            Repeater {
                model: slides.groups
                MenuItem { text: modelData.name; onTriggered: SlideOps.setGroup(root.path, ctx.cue, modelData.uuid) }
            }
            MenuSeparator {}
            MenuItem { text: qsTr("New Group…"); onTriggered: newGroup.open() }
        }
        Menu {
            title: qsTr("Label")
            MenuItem { text: qsTr("None"); onTriggered: root.slideOp(() => { SlideOps.setLabel(root.path, ctx.cue, "", "transparent"); return -1 }) }
            Repeater { model: Prefs.labels; MenuItem { text: modelData.name; onTriggered: root.slideOp(() => { SlideOps.setLabel(root.path, ctx.cue, modelData.name, modelData.color); return -1 }) } }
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
        MenuItem { text: qsTr("Actions & Go to Next Timer…"); onTriggered: root.openActions(ctx.cue) }
        MenuItem { text: qsTr("Transition…"); onTriggered: Screens.openWindow("transitions:cue:" + ctx.cue) }
        MenuItem { text: qsTr("Media Inspector…"); enabled: ctx.cue >= 0 && ctx.opened && MediaPlaylists.slideMedia(root.path, ctx.cue).uuid !== undefined; onTriggered: Screens.openWindow("mediaInspector:" + ctx.cue) }
        MenuItem { text: qsTr("Enable / Disable Slide"); onTriggered: SlideOps.toggleEnabled(root.path, ctx.cue) }
        MenuItem { text: qsTr("Copy Text"); onTriggered: SlideOps.copyText(root.path, ctx.cue) }
    }

    Dialog {
        id: newGroup
        title: qsTr("New Group")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: groupName; placeholderText: qsTr("Name"); width: 220 }
        onAccepted: { SlideOps.newGroup(root.path, ctx.cue, groupName.text); groupName.text = "" }
    }

    Menu {
        id: viewMenu
        MenuItem { text: qsTr("Show Action Icons"); checkable: true; checked: root.showActions; onTriggered: { root.showActions = checked; Prefs.setValue("show/actionIcons", checked) } }
        Menu {
            title: qsTr("Easy View Text Size")
            Repeater { model: [12, 15, 18, 24, 32]; MenuItem { text: modelData; checkable: true; checked: root.easySize === modelData; onTriggered: { root.easySize = modelData; Prefs.setValue("show/easySize", modelData) } } }
        }
    }

    ActionsSlideWindow { id: slideActions; objectName: "slideActions" }
}
