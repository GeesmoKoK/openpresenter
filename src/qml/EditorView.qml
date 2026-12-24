import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import OpenPresenter

// Edit mode (SPEC §3.2): slide navigator + object list | editor toolbar, canvas, notes/zoom | inspector.
Rectangle {
    id: root
    color: Theme.window
    palette.dark: Theme.textDim
    palette.placeholderText: Theme.textDisabled
    property string path
    property int cue: -1
    property bool active: visible
    property bool theme: false        // Theme Editor: path is a theme file
    signal themePicked(string path)
    readonly property bool hasSel: EditorOps.selection.length > 0
    readonly property bool typing: canvas.editing >= 0 || (Window.activeFocusItem && Window.activeFocusItem.hasOwnProperty("cursorPosition"))

    SlidesModel { id: slides; path: root.path }
    onPathChanged: { saveField(); EditorOps.path = path; cue = slides.count ? slides.cueAt(0) : -1; EditorOps.cue = cue }   // cue may keep its value, then onCueChanged stays silent
    onCueChanged: { saveField(); EditorOps.cue = cue }
    // what is typed in a field belongs to the slide it was typed for: fields save when they lose the focus
    function saveField() {
        const f = Window.activeFocusItem
        if (!f || !f.hasOwnProperty("cursorPosition") || canvas.editing >= 0) return
        for (let i = f; i; i = i.parent) if (i === root) { Window.window.contentItem.forceActiveFocus(); return }
    }
    Component.onCompleted: { EditorOps.path = path; EditorOps.cue = cue }
    Connections {
        target: slides
        function onContentChanged() { if (root.cue < 0 || slides.rowOfCue(root.cue) < 0) root.cue = slides.count ? slides.cueAt(0) : -1 }
    }
    Timer {   // UI audit hooks (see EditorOps::env)
        interval: 300; running: EditorOps.env("OPENPRESENTER_EDIT_SELECT").length > 0
        onTriggered: {
            EditorOps.selection = [Number(EditorOps.env("OPENPRESENTER_EDIT_SELECT"))]
            inspector.objectTab = Number(EditorOps.env("OPENPRESENTER_EDIT_TAB") || 0)
            inspector.slideTab = inspector.objectTab
            if (EditorOps.env("OPENPRESENTER_EDIT_CMD")) EditorOps.env("OPENPRESENTER_EDIT_CMD").split(",").forEach(c => root.command(c))
            if (EditorOps.env("OPENPRESENTER_EDIT_TEXT")) canvas.startEditing(EditorOps.selection[0])
        }
    }

    Connections {   // undo may jump to another slide
        target: EditorOps
        function onTargetChanged() { if (EditorOps.path === root.path && EditorOps.cue >= 0 && root.cue !== EditorOps.cue) root.cue = EditorOps.cue }
    }
    onVisibleChanged: if (!visible) canvas.stopEditing()
    property var ownSlides: null      // {add(), duplicate(cue), remove(cue)}: slides that belong to something else, like props
    // a note that is being typed is of the slide that is left
    function leaveField() { const w = root.Window.window; if (w && w.leaveField) w.leaveField() }
    function addSlide() { leaveField(); if (ownSlides) ownSlides.add(); else slideOp(() => SlideOps.addSlide(root.path, "", root.cue)) }
    function slideOp(f) { leaveField(); let c = -1; EditorOps.beginSlideOp(); try { c = f() } finally { EditorOps.endSlideOp() } if (c >= 0) root.cue = c }

    property var copiedStyle: null
    // Editor/Edit menu commands (SPEC §2.3, §2.7)
    function command(c) {
        const p = EditorOps.props
        switch (c) {
        case "undo": EditorOps.undo(); break
        case "redo": EditorOps.redo(); break
        case "cut": EditorOps.cutSelected(); break
        case "copy": EditorOps.copySelected(); break
        case "paste": { const t = canvas.textItem; if (EditorOps.editingIndex >= 0 && t) EditorOps.pasteText(t.textDocument, t.selectionStart, t.selectionEnd); else EditorOps.paste(); break }
        case "copyTextStyle": if (hasSel) copiedStyle = EditorOps.textStyle(); break
        case "pasteTextStyle": if (hasSel && copiedStyle) EditorOps.setProp("textStyle", copiedStyle); break
        case "pasteMatchStyle": if (EditorOps.editingIndex >= 0) EditorOps.pastePlain(); else EditorOps.paste(); break
        case "duplicate": EditorOps.duplicateSelected(); break
        case "delete": EditorOps.removeSelected(); break
        case "selectAll": EditorOps.selectAll(); break
        case "deselect": canvas.stopEditing(); EditorOps.selection = []; break
        case "showFonts": inspector.objectTab = 0; break
        case "bold": case "italic": case "underline": EditorOps.setProp(c, !p[c]); break
        case "bigger": EditorOps.setProp("font.grow", 2); break
        case "smaller": EditorOps.setProp("font.grow", -2); break
        case "tighten": EditorOps.setProp("kerning.delta", -0.5); break
        case "loosen": EditorOps.setProp("kerning.delta", 0.5); break
        case "alignTextLeft": EditorOps.setProp("align", 0); break
        case "alignTextCenter": EditorOps.setProp("align", 1); break
        case "alignTextRight": EditorOps.setProp("align", 2); break
        case "justify": EditorOps.setProp("align", 3); break
        case "front": case "forward": case "backward": case "back": EditorOps.arrange(c); break
        case "fit": canvas.fit(); break
        case "lock": EditorOps.setProp("locked", !p.locked); break
        case "hide": EditorOps.setProp("hidden", !p.hidden); break
        case "insertText": EditorOps.insert("text"); break
        case "insertMedia": mediaDialog.replace = false; mediaDialog.open(); break
        case "insertWeb": EditorOps.insert("web", "https://"); inspector.objectTab = 1; break
        case "insertTicker": EditorOps.insert("ticker"); break
        default:
            if (c.startsWith("shape:")) EditorOps.insert("shape", Number(c.slice(6)))
            else if (c.startsWith("align:")) EditorOps.align(c.slice(6))
            else if (c.startsWith("videoInput:")) EditorOps.insert("videoInput", Number(c.slice(11)))
        }
    }

    readonly property bool keys: active && !typing && (ownSlides ? KeyMap.focusWindow === Window.window : KeyMap.mainFocused)
    Shortcut { sequences: ["Delete", "Backspace"]; enabled: root.keys && root.hasSel; onActivated: EditorOps.removeSelected() }
    Shortcut { sequence: "Left"; enabled: root.keys && root.hasSel; onActivated: EditorOps.nudge(-1, 0) }
    Shortcut { sequence: "Right"; enabled: root.keys && root.hasSel; onActivated: EditorOps.nudge(1, 0) }
    Shortcut { sequence: "Up"; enabled: root.keys && root.hasSel; onActivated: EditorOps.nudge(0, -1) }
    Shortcut { sequence: "Down"; enabled: root.keys && root.hasSel; onActivated: EditorOps.nudge(0, 1) }
    Shortcut { sequence: "Shift+Left"; enabled: root.keys && root.hasSel; onActivated: EditorOps.nudge(-10, 0) }
    Shortcut { sequence: "Shift+Right"; enabled: root.keys && root.hasSel; onActivated: EditorOps.nudge(10, 0) }
    Shortcut { sequence: "Shift+Up"; enabled: root.keys && root.hasSel; onActivated: EditorOps.nudge(0, -10) }
    Shortcut { sequence: "Shift+Down"; enabled: root.keys && root.hasSel; onActivated: EditorOps.nudge(0, 10) }
    Shortcut { sequence: "Return"; enabled: root.keys && EditorOps.selection.length === 1; onActivated: canvas.startEditing(EditorOps.selection[0]) }
    Shortcut { sequence: "Escape"; enabled: root.keys && root.hasSel; onActivated: EditorOps.selection = [] }

    FileDialog {
        id: mediaDialog
        property bool replace: false
        title: qsTr("Choose Media")
        nameFilters: [qsTr("Media (*.png *.jpg *.jpeg *.gif *.bmp *.tif *.tiff *.webp *.heic *.mp4 *.mov *.m4v *.avi *.mkv *.webm)"), qsTr("All files (*)")]
        onAccepted: replace ? EditorOps.setProp("media.file", selectedFile.toString()) : EditorOps.insert("media", selectedFile.toString())
    }

    component Tb: ToolButtonPP { showLabel: true; implicitWidth: Math.max(40, implicitContentWidth + 10) }
    component IconBtn: ToolButton {
        property string iconName
        property string tip
        implicitWidth: 28; implicitHeight: 28
        contentItem: Icon { name: parent.iconName; size: 18; color: parent.enabled ? Theme.text : Theme.textDisabled }
        background: Rectangle { color: parent.down ? Theme.controlPressed : parent.hovered ? Theme.controlHover : "transparent" }
        ToolTip.visible: hovered && tip.length > 0
        ToolTip.text: tip
        ToolTip.delay: 500
    }

    SheetEdge { of: leftSheet }
    SheetEdge { of: centreSheet }
    SheetEdge { of: inspector }
    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ------------------------------------------------------------ left: navigator + object list
        SplitView {
            id: leftSheet
            Layout.preferredWidth: 200; Layout.fillHeight: true
            orientation: Qt.Vertical
            handle: Rectangle { implicitHeight: 1; color: Theme.separator }
            Rectangle {
                SplitView.fillHeight: true
                color: Theme.panel
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.toolbar
                        Text { x: 8; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Slides"); color: Theme.textDim; font.pixelSize: Theme.small; font.weight: Font.DemiBold }
                        IconBtn { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; iconName: "plus"; tip: qsTr("New Slide")
                                  onClicked: root.addSlide() }
                    }
                    RowLayout {
                        visible: root.theme
                        Layout.fillWidth: true; Layout.margins: 6
                        spacing: 2
                        ComboBox {
                            objectName: "themeSelector"
                            Layout.fillWidth: true; implicitHeight: 24; font.pixelSize: Theme.small
                            model: Themes.themes; textRole: "name"
                            currentIndex: Themes.themes.findIndex(t => t.path === root.path)
                            onActivated: (i) => root.themePicked(Themes.themes[i].path)
                        }
                        IconBtn { iconName: "dots"; tip: qsTr("Theme"); onClicked: themeMenu.popup() }
                        Menu {
                            id: themeMenu
                            MenuItem { text: qsTr("New Theme"); onTriggered: root.themePicked(Themes.add("")) }
                            MenuItem { text: qsTr("Duplicate Theme"); onTriggered: root.themePicked(Themes.add("", root.path)) }
                            MenuItem { text: qsTr("Rename Theme…"); onTriggered: renameDialog.ask(false) }
                            MenuItem { text: qsTr("Delete Theme"); onTriggered: if (Themes.remove(root.path)) root.themePicked("") }
                        }
                    }
                    Dialog {
                        id: renameDialog
                        property bool slide
                        readonly property var current: Themes.themes.find(t => t.path === root.path) || ({ name: "", slides: [] })
                        function ask(s) { slide = s; nameField.text = s ? current.slides[root.cue] : current.name; open(); nameField.forceActiveFocus(); nameField.selectAll() }
                        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
                        title: slide ? qsTr("Rename Theme Slide") : qsTr("Rename Theme")
                        standardButtons: Dialog.Ok | Dialog.Cancel
                        TextField { id: nameField; width: 240; onAccepted: renameDialog.accept() }
                        onAccepted: slide ? root.slideOp(() => { SlideOps.setLabel(root.path, root.cue, nameField.text, "transparent"); return -1 }) : root.themePicked(Themes.rename(root.path, nameField.text))
                    }
                    ListView {
                        id: nav
                        objectName: "editorNavigator"
                        Layout.fillWidth: true; Layout.fillHeight: true
                        clip: true
                        model: slides
                        spacing: 6
                        topMargin: 6; bottomMargin: 6
                        ScrollBar.vertical: ScrollBar {}
                        section.property: "group"
                        section.delegate: Text { leftPadding: 10; height: 18; textFormat: Text.PlainText; text: section; color: Theme.textDim; font.pixelSize: Theme.tiny; verticalAlignment: Text.AlignVCenter }
                        delegate: SlideTile {
                            required property var model
                            width: nav.width; inset: 10; height: (width - 20) * 9 / 16 + 22
                            path: root.path; cue: model.cue; number: model.number; group: model.group; groupColor: model.groupColor
                            label: model.label; labelColor: model.labelColor || "transparent"
                            selected: root.cue === model.cue
                            onClicked: (m) => { canvas.forceActiveFocus(); root.cue = model.cue; if (m.button === Qt.RightButton) navMenu.popup() }
                        }
                        Menu {
                            id: navMenu
                            MenuItem { text: qsTr("New Slide"); onTriggered: root.addSlide() }
                            MenuItem { text: qsTr("Duplicate"); onTriggered: root.ownSlides ? root.ownSlides.duplicate(root.cue) : root.slideOp(() => SlideOps.duplicateSlide(root.path, root.cue)) }
                            MenuItem { text: qsTr("Rename…"); visible: root.theme; height: visible ? implicitHeight : 0; onTriggered: renameDialog.ask(true) }
                            MenuItem { text: qsTr("Copy Text"); onTriggered: SlideOps.copyText(root.path, [root.cue]) }
                            MenuSeparator {}
                            MenuItem { text: qsTr("Delete"); enabled: slides.count > 1; onTriggered: {
                                const row = slides.rowOfCue(root.cue)
                                EditorOps.selection = []   // the next slide may take the same index
                                if (root.ownSlides) { root.ownSlides.remove(root.cue); return }
                                root.slideOp(() => { SlideOps.deleteSlide(root.path, root.cue); return -1 })
                                root.cue = slides.cueAt(Math.min(row, slides.count - 1))   // cue indexes shifted
                            } }
                        }
                    }
                }
            }
            // Object list (z-order, front at top)
            Rectangle {
                SplitView.preferredHeight: 220; SplitView.minimumHeight: 90
                color: Theme.panel
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 26; color: Theme.toolbar
                        Text { x: 8; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Objects"); color: Theme.textDim; font.pixelSize: Theme.small; font.weight: Font.DemiBold }
                    }
                    ListView {
                        id: objList
                        objectName: "editorObjectList"
                        Layout.fillWidth: true; Layout.fillHeight: true
                        clip: true
                        model: EditorOps.elements.length
                        ScrollBar.vertical: ScrollBar {}
                        property int renaming: -1
                        Menu {
                            id: objMenu
                            MenuItem { text: qsTr("Rename"); onTriggered: objList.renaming = EditorOps.selection[0] }
                            MenuItem { text: EditorOps.props.hidden ? qsTr("Show") : qsTr("Hide"); onTriggered: root.command("hide") }
                            MenuItem { text: EditorOps.props.locked ? qsTr("Unlock") : qsTr("Lock"); onTriggered: root.command("lock") }
                            MenuSeparator {}
                            MenuItem { text: qsTr("Delete"); onTriggered: EditorOps.removeSelected() }
                        }
                        delegate: Rectangle {
                            id: row
                            required property int index
                            readonly property int el: EditorOps.elements.length - 1 - index
                            readonly property var e: EditorOps.elements[el] || ({})
                            readonly property bool sel: EditorOps.selection.indexOf(el) >= 0
                            width: objList.width; height: Theme.rowHeight
                            color: sel ? Theme.picked : index % 2 ? Theme.panelAlt : "transparent"
                            MouseArea {
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                preventStealing: true   // a drag moves the row, not the list
                                property real pressY
                                onPressed: (m) => {
                                    canvas.forceActiveFocus()
                                    pressY = m.y
                                    if (m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) {
                                        const s = EditorOps.selection.slice(), k = s.indexOf(row.el)
                                        if (k >= 0) s.splice(k, 1); else s.push(row.el)
                                        EditorOps.selection = s
                                    } else if (!row.sel) EditorOps.selection = [row.el]
                                    if (m.button === Qt.RightButton) objMenu.popup()
                                }
                                onReleased: (m) => {   // drag to reorder
                                    const rows = Math.round((m.y - pressY) / row.height)
                                    if (rows !== 0 && m.button === Qt.LeftButton) EditorOps.moveElement(row.el, Math.max(0, Math.min(EditorOps.elements.length - 1, row.el - rows)))
                                }
                                onDoubleClicked: objList.renaming = row.el
                            }
                            Icon { x: 6; anchors.verticalCenter: parent.verticalCenter; size: 14; color: Theme.textDim
                                   name: row.e.kind === "text" ? "text" : row.e.kind === "media" ? "image" : "shape" }
                            Text {
                                x: 26; width: parent.width - 80; anchors.verticalCenter: parent.verticalCenter
                                textFormat: Text.PlainText; text: row.e.name || qsTr("Object"); elide: Text.ElideRight
                                color: row.e.hidden ? Theme.textDisabled : Theme.text; font.pixelSize: Theme.small
                            }
                            TextField {
                                id: rename
                                objectName: "objectName"
                                visible: objList.renaming === row.el
                                onVisibleChanged: if (visible) { text = row.e.name || ""; forceActiveFocus(); selectAll() }
                                x: 22; width: parent.width - 76; height: parent.height
                                text: row.e.name || ""; font.pixelSize: Theme.small; color: Theme.text
                                background: Rectangle { color: Theme.control }
                                onEditingFinished: { if (!visible) return; objList.renaming = -1; if (text !== row.e.name) EditorOps.setElementFlag(row.el, "name", text) }
                                onAccepted: canvas.forceActiveFocus()   // ends the editing; the keys are for the object again
                                Keys.onEscapePressed: { objList.renaming = -1; canvas.forceActiveFocus() }
                            }
                            IconBtn { anchors.right: lockBtn.left; anchors.verticalCenter: parent.verticalCenter; implicitWidth: 22; implicitHeight: 20
                                      iconName: "eye"; opacity: row.e.hidden ? 0.35 : 1; tip: row.e.hidden ? qsTr("Show") : qsTr("Hide")
                                      onClicked: EditorOps.setElementFlag(row.el, "hidden", !row.e.hidden) }
                            IconBtn { id: lockBtn; anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter; implicitWidth: 22; implicitHeight: 20
                                      iconName: "lock"; opacity: row.e.locked ? 1 : 0.35; tip: row.e.locked ? qsTr("Unlock") : qsTr("Lock")
                                      onClicked: EditorOps.setElementFlag(row.el, "locked", !row.e.locked) }
                        }
                    }
                }
            }
        }
        SplitBar { Layout.fillHeight: true }

        // ------------------------------------------------------------ centre: toolbar, canvas, footer
        ColumnLayout {
            id: centreSheet
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 0
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: Theme.toolbarHeight
                color: Theme.toolbar
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                    spacing: 2
                    Tb { text: qsTr("Text"); iconName: "text"; onClicked: root.command("insertText") }
                    Tb { text: qsTr("Shape"); iconName: "shape"; onClicked: shapeMenu.popup()
                         Menu {
                             id: shapeMenu
                             Repeater {
                                 model: [[1, qsTr("Rectangle")], [11, qsTr("Rounded Rectangle")], [2, qsTr("Ellipse")], [3, qsTr("Isosceles Triangle")], [4, qsTr("Right Triangle")],
                                         [5, qsTr("Rhombus")], [6, qsTr("Star")], [7, qsTr("Polygon")], [9, qsTr("Right Arrow")], [10, qsTr("Double Arrow")], [8, qsTr("Custom")]]
                                 MenuItem { required property var modelData; text: modelData[1]; onTriggered: root.command("shape:" + modelData[0]) }
                             }
                         } }
                    Tb { text: qsTr("Media"); iconName: "media"; onClicked: root.command("insertMedia") }
                    Tb { text: qsTr("Video Input"); iconName: "livevideo"; onClicked: viMenu.popup()
                         Menu {
                             id: viMenu
                             Repeater { model: 4; MenuItem { required property int index; text: qsTr("Video Input %1").arg(index + 1); onTriggered: root.command("videoInput:" + index) } }
                         } }
                    Tb { text: qsTr("Web"); iconName: "web"; onClicked: root.command("insertWeb") }
                    Tb { text: qsTr("Ticker"); iconName: "ticker"; onClicked: root.command("insertTicker") }
                    Item { Layout.fillWidth: true }
                    IconBtn { iconName: "undo"; tip: qsTr("Undo"); enabled: EditorOps.canUndo; onClicked: EditorOps.undo() }
                    IconBtn { iconName: "redo"; tip: qsTr("Redo"); enabled: EditorOps.canRedo; onClicked: EditorOps.redo() }
                    Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 24; color: Theme.highlight }
                    IconBtn { iconName: "alignLeft"; tip: qsTr("Align Left"); enabled: root.hasSel; onClicked: EditorOps.align("left") }
                    IconBtn { iconName: "alignHCenter"; tip: qsTr("Align Center"); enabled: root.hasSel; onClicked: EditorOps.align("hcenter") }
                    IconBtn { iconName: "alignRight"; tip: qsTr("Align Right"); enabled: root.hasSel; onClicked: EditorOps.align("right") }
                    IconBtn { iconName: "alignTop"; tip: qsTr("Align Top"); enabled: root.hasSel; onClicked: EditorOps.align("top") }
                    IconBtn { iconName: "alignVCenter"; tip: qsTr("Align Middle"); enabled: root.hasSel; onClicked: EditorOps.align("vcenter") }
                    IconBtn { iconName: "alignBottom"; tip: qsTr("Align Bottom"); enabled: root.hasSel; onClicked: EditorOps.align("bottom") }
                    IconBtn { iconName: "distH"; tip: qsTr("Distribute Horizontally"); enabled: EditorOps.selection.length > 2; onClicked: EditorOps.align("distH") }
                    IconBtn { iconName: "distV"; tip: qsTr("Distribute Vertically"); enabled: EditorOps.selection.length > 2; onClicked: EditorOps.align("distV") }
                    Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 24; color: Theme.highlight }
                    IconBtn { iconName: "front"; tip: qsTr("Bring to Front"); enabled: root.hasSel; onClicked: EditorOps.arrange("front") }
                    IconBtn { iconName: "back"; tip: qsTr("Send to Back"); enabled: root.hasSel; onClicked: EditorOps.arrange("back") }
                    Item { Layout.preferredWidth: 8 }
                    Tb { text: qsTr("Stickers"); iconName: "sticker"; enabled: false; ToolTip.text: qsTr("Stickers (coming later)") }
                }
            }
            EditorCanvas {
                id: canvas
                Layout.fillWidth: true; Layout.fillHeight: true
                onContextMenuRequested: canvasMenu.popup()
                Menu {
                    id: canvasMenu
                    MenuItem { text: qsTr("Cut"); enabled: root.hasSel; onTriggered: EditorOps.cutSelected() }
                    MenuItem { text: qsTr("Copy"); enabled: root.hasSel; onTriggered: EditorOps.copySelected() }
                    MenuItem { text: qsTr("Paste"); enabled: EditorOps.canPaste; onTriggered: EditorOps.paste() }
                    MenuItem { text: qsTr("Duplicate"); enabled: root.hasSel; onTriggered: EditorOps.duplicateSelected() }
                    MenuItem { text: qsTr("Delete"); enabled: root.hasSel; onTriggered: EditorOps.removeSelected() }
                    MenuSeparator {}
                    Menu {
                        title: qsTr("Arrange"); enabled: root.hasSel
                        MenuItem { text: qsTr("Bring to Front"); onTriggered: EditorOps.arrange("front") }
                        MenuItem { text: qsTr("Bring Forward"); onTriggered: EditorOps.arrange("forward") }
                        MenuItem { text: qsTr("Send Backward"); onTriggered: EditorOps.arrange("backward") }
                        MenuItem { text: qsTr("Send to Back"); onTriggered: EditorOps.arrange("back") }
                    }
                    MenuItem { text: EditorOps.props.locked ? qsTr("Unlock") : qsTr("Lock"); enabled: root.hasSel; onTriggered: root.command("lock") }
                    MenuItem { text: EditorOps.props.hidden ? qsTr("Show") : qsTr("Hide"); enabled: root.hasSel; onTriggered: root.command("hide") }
                }
            }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.separator }
            // notes (collapsible)
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 80
                visible: notesBtn.checked
                color: Theme.panel
                ScrollView {
                    anchors.fill: parent; anchors.margins: 4
                    TextArea {
                        id: notes
                        objectName: "editorNotes"
                        placeholderText: qsTr("Slide notes")
                        wrapMode: TextEdit.Wrap; color: Theme.text; font.pixelSize: Theme.body
                        background: null
                        text: EditorOps.props["slide.notes"] || ""
                        onEditingFinished: { EditorOps.setProp("slide.notes", text); text = Qt.binding(() => EditorOps.props["slide.notes"] || "") }
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: Theme.footerHeight
                color: Theme.toolbar
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                    spacing: 6
                    Button { id: notesBtn; text: qsTr("Notes"); checkable: true; checked: true; font.pixelSize: Theme.small; implicitHeight: 22
                             background: Rectangle { color: notesBtn.checked ? Theme.controlPressed : Theme.control } }
                    IconBtn { iconName: "ruler"; tip: qsTr("Rulers"); opacity: canvas.rulers ? 1 : 0.4; onClicked: canvas.rulers = !canvas.rulers }
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        color: Theme.textDim; font.pixelSize: Theme.small
                        textFormat: Text.PlainText; text: EditorOps.selection.length === 1 && EditorOps.elements[EditorOps.selection[0]]
                              ? (() => { const e = EditorOps.elements[EditorOps.selection[0]]; return e.name + "   X " + Math.round(e.x) + "  Y " + Math.round(e.y) + "  W " + Math.round(e.w) + "  H " + Math.round(e.h) })()
                              : EditorOps.selection.length > 1 ? qsTr("%1 objects").arg(EditorOps.selection.length) : ""
                    }
                    Text { text: Math.round(canvas.zoom * 100) + "%"; color: Theme.textDim; font.pixelSize: Theme.small; Layout.preferredWidth: 36; horizontalAlignment: Text.AlignRight }
                    Slider {
                        Layout.preferredWidth: 140; Layout.preferredHeight: 22
                        from: 0.05; to: 2
                        value: canvas.zoom
                        onMoved: canvas.setZoom(value)
                    }
                    Button { text: qsTr("Fit"); font.pixelSize: Theme.small; implicitHeight: 22; onClicked: canvas.fit()
                             background: Rectangle { color: canvas.autoFit ? Theme.controlPressed : Theme.control } }
                }
            }
        }
        SplitBar { Layout.fillHeight: true }

        // ------------------------------------------------------------ right: inspector
        EditorInspector {
            id: inspector
            Layout.preferredWidth: 300; Layout.fillHeight: true
            onTyped: canvas.resumeText()     // a number for the text being edited: go on typing in the text
            onOpenMediaFile: { mediaDialog.replace = true; mediaDialog.open() }
        }
    }
}
