import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Reflow mode (SPEC §3.3): the text of the whole presentation, one block per slide. A divider with the slide's number,
// group and menu, then its text. Alt+Return splits a slide at the cursor, Backspace at its start joins it to the one before.
// Edits go straight to the document through EditorOps' undo and autosave.
Rectangle {
    id: root
    color: Theme.panel
    property string path
    readonly property int row: list.currentIndex   // the block with the cursor

    ReflowModel { id: blocks; path: root.path; onPathChanged: list.currentIndex = count ? 0 : -1 }
    SlidesModel { id: slides; path: root.path }     // the file's groups, for the menu
    // coming back from another mode: keys work without a click
    onVisibleChanged: if (visible) Qt.callLater(() => { if (root.visible) root.forceActiveFocus() })

    function editorAt(r) {
        if (r < 0 || r >= blocks.count) return null
        list.forceLayout()
        list.positionViewAtIndex(r, ListView.Contain)
        const b = list.itemAtIndex(r)
        return b ? b.editor : null
    }
    // puts the cursor in a block; pos < 0 = at the end
    function focusBlock(r, pos) {
        const e = editorAt(r)
        if (!e) { root.forceActiveFocus(); return }
        list.currentIndex = r
        e.forceActiveFocus()
        e.cursorPosition = pos < 0 ? e.length : Math.min(pos, e.length)
        root.reveal(e)
    }
    // after a popup: it gives the focus back to the block it was opened from, which may be gone
    function refocus() { if (visible && !slideMenu.visible && !newGroup.visible) { const e = editorAt(row); (e || root).forceActiveFocus() } }
    // Up/Down leave a block at its first/last line and keep the column
    function step(e, r, d) {
        const y = e.cursorRectangle.y
        if (d < 0 ? y > e.positionToRectangle(0).y + 1 : y < e.positionToRectangle(e.length).y - 1) return false
        const x = e.cursorRectangle.x, t = editorAt(r + d)
        if (!t) return false
        focusBlock(r + d, t.positionAt(x, t.positionToRectangle(d < 0 ? t.length : 0).y + 2))
        return true
    }
    function reveal(e) {
        const top = e.mapToItem(list.contentItem, 0, e.cursorRectangle.y).y, bottom = top + e.cursorRectangle.height
        if (top < list.contentY + 4) list.contentY = Math.max(list.originY - list.topMargin, top - 28)
        else if (bottom > list.contentY + list.height - 8) list.contentY = bottom - list.height + 8
    }
    function split() {
        const e = editorAt(row)
        if (e && blocks.split(row, e.cursorPosition)) focusBlock(row + 1, 0)
    }
    function merge(r) { const at = blocks.merge(r); if (at >= 0) focusBlock(r - 1, at) }
    function insertEmpty() {
        const e = editorAt(row)
        if (e && blocks.split(row, e.length)) focusBlock(row + 1, 0)
        else slideOp(() => SlideOps.addSlide(root.path, "", blocks.cueAt(row)))
    }
    // SlideOps edits as one undo step; the cursor stays in the same slide wherever that goes, or enters the new one
    function slideOp(f) {
        const id = blocks.uuidAt(row)
        EditorOps.beginSlideOp(root.path)
        let c
        try { c = f() } finally { EditorOps.endSlideOp() }
        let r = blocks.rowOf(id)
        if (c >= 0) for (let i = 0; i < blocks.count; ++i) if (blocks.cueAt(i) === c) r = i
        focusBlock(r, 0)
    }
    function command(c) {
        if (c !== "undo" && c !== "redo") return
        const r = row, id = blocks.uuidAt(r), old = editorAt(r), pos = old ? old.cursorPosition : 0
        const above = r > 0 ? editorAt(r - 1) : null, join = above ? above.length : 0
        if (c === "undo") EditorOps.undo(path); else EditorOps.redo(path)
        const now = blocks.rowOf(id)
        if (now >= 0) focusBlock(now, pos)
        else focusBlock(Math.max(0, Math.min(r - 1, blocks.count - 1)), join)   // the slide is gone, e.g. a split undone: back to where it was made
    }
    function undoKey(e) { return e.matches(StandardKey.Undo) ? "undo" : e.matches(StandardKey.Redo) || (e.key === Qt.Key_Y && e.modifiers === Qt.ControlModifier) ? "redo" : "" }
    // without a cursor in a block, e.g. after a click beside the text
    Keys.onShortcutOverride: (e) => { if (undoKey(e)) e.accepted = true }
    Keys.onPressed: (e) => { const c = undoKey(e); if (c) { command(c); e.accepted = true } }

    // Settings ▸ Groups first, then the file's own groups (as in Show mode)
    readonly property var groupChoices: {
        if (slides.count < 0) return undefined
        const global = Prefs.groups, names = global.map(g => g.name.toLowerCase())
        return global.concat(slides.groups.filter(g => names.indexOf(g.name.toLowerCase()) < 0))
    }
    function assignGroup(g) {
        slideOp(() => { SlideOps.assignGroup(root.path, blocks.cueAt(row), g); return -1 })
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: Theme.headerHeight; color: Theme.toolbar
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 8
                Text { text: root.path ? DocStore.name(root.path) : qsTr("No presentation selected"); textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 13; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                Text { text: qsTr("%1 slides").arg(blocks.count); color: Theme.textDim; font.pixelSize: Theme.small }
                ToolButtonPP { objectName: "reflowUndo"; iconName: "undo"; showLabel: false; implicitWidth: 28; focusPolicy: Qt.NoFocus; enabled: EditorOps.canUndo; ToolTip.text: qsTr("Undo"); onClicked: root.command("undo") }
                ToolButtonPP { objectName: "reflowRedo"; iconName: "redo"; showLabel: false; implicitWidth: 28; focusPolicy: Qt.NoFocus; enabled: EditorOps.canRedo; ToolTip.text: qsTr("Redo"); onClicked: root.command("redo") }
                Button { objectName: "reflowSplit"; implicitHeight: 26; focusPolicy: Qt.NoFocus; text: qsTr("Insert Slide Break"); enabled: root.row >= 0; onClicked: root.split(); ToolTip.text: "Alt+Return"; ToolTip.visible: hovered }
                Button { objectName: "reflowEmpty"; implicitHeight: 26; focusPolicy: Qt.NoFocus; text: qsTr("Insert Empty Slide"); enabled: !!root.path; onClicked: root.insertEmpty() }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
        }
        SplitView {
            Layout.fillWidth: true; Layout.fillHeight: true
            handle: Rectangle { implicitWidth: 1; color: Theme.separator }
            Rectangle {
                SplitView.fillWidth: true
                color: Theme.panel
                ListView {
                    id: list
                    objectName: "reflowList"
                    anchors.fill: parent
                    clip: true
                    model: blocks
                    // the current block is never destroyed, so its cursor survives scrolling
                    highlightFollowsCurrentItem: false
                    keyNavigationEnabled: false
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    onCurrentIndexChanged: if (currentIndex >= 0) thumbs.positionViewAtIndex(currentIndex, ListView.Contain)
                    onContentYChanged: if (moving) { const i = indexAt(20, contentY + height / 2); if (i >= 0) thumbs.positionViewAtIndex(i, ListView.Contain) }
                    delegate: FocusScope {   // the list gives the focus to its current block: this hands it on to the text
                        id: block
                        required property int index
                        required property string text
                        required property bool hasText
                        required property string group
                        required property color groupColor
                        required property string label
                        required property color labelColor
                        property alias editor: edit
                        property bool loading: false
                        width: list.width
                        height: divider.height + edit.height
                        function load() {
                            if (edit.text === text) return
                            const pos = edit.cursorPosition
                            loading = true; edit.text = text; loading = false
                            edit.cursorPosition = Math.min(pos, edit.length)
                        }
                        Component.onCompleted: load()
                        onTextChanged: if (!loading) load()

                        Rectangle {
                            id: divider
                            objectName: "reflowDivider"
                            width: parent.width; height: 26
                            color: Theme.panelAlt
                            readonly property color ink: Theme.text
                            Rectangle { x: 10; anchors.verticalCenter: parent.verticalCenter; width: 4; height: 12; color: block.groupColor }
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 20; anchors.rightMargin: 14
                                spacing: 8
                                Text { objectName: "reflowNumber"; text: block.index + 1; color: divider.ink; font.family: Theme.font; font.pixelSize: Theme.body; font.bold: true }
                                Text { objectName: "reflowGroup"; Layout.fillWidth: true; text: block.group; textFormat: Text.PlainText; color: divider.ink; font.family: Theme.font; font.pixelSize: Theme.body; font.weight: Font.DemiBold; elide: Text.ElideRight }
                                Rectangle {
                                    visible: block.label.length > 0
                                    Layout.preferredWidth: Math.min(200, labelText.implicitWidth + 12); Layout.preferredHeight: 16;
                                    color: block.labelColor.a > 0 ? block.labelColor : Theme.control
                                    Text { id: labelText; anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6; verticalAlignment: Text.AlignVCenter; text: block.label; textFormat: Text.PlainText; elide: Text.ElideRight
                                           color: (parent.color.r * 0.299 + parent.color.g * 0.587 + parent.color.b * 0.114) > 0.6 ? "black" : "white"; font.family: Theme.font; font.pixelSize: Theme.tiny }
                                }
                                AbstractButton {
                                    id: arrow
                                    objectName: "reflowMenuButton"
                                    Layout.preferredWidth: 24; Layout.preferredHeight: 18
                                    focusPolicy: Qt.NoFocus
                                    hoverEnabled: true
                                    Accessible.name: qsTr("Slide %1 options").arg(block.index + 1)
                                    background: Rectangle { color: divider.ink; opacity: arrow.down ? 0.35 : arrow.hovered ? 0.2 : 0 }
                                    contentItem: Item { Icon { anchors.centerIn: parent; name: "chevron"; size: 16; stroke: 2; color: divider.ink } }
                                    onClicked: { edit.forceActiveFocus(); slideMenu.popup(arrow, 0, arrow.height) }
                                }
                            }
                        }
                        TextArea {
                            id: edit
                            objectName: "reflowText"
                            focus: true
                            readonly property bool keepsTyping: true
                            anchors.top: divider.bottom
                            width: parent.width
                            height: Math.max(implicitHeight, 40)
                            readOnly: !block.hasText
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            color: Theme.text
                            selectionColor: Theme.select; selectedTextColor: Theme.selectInk
                            font.family: Theme.font; font.pixelSize: 15
                            leftPadding: 24; rightPadding: 24; topPadding: 8; bottomPadding: 12
                            background: Rectangle { color: edit.activeFocus ? Theme.panelAlt : "transparent" }
                            placeholderText: block.hasText ? qsTr("No text") : qsTr("This slide has no text object")
                            Accessible.name: qsTr("Text of slide %1").arg(block.index + 1)
                            onTextChanged: if (!block.loading) { block.loading = true; blocks.setText(block.index, text); block.loading = false }
                            onActiveFocusChanged: if (activeFocus) list.currentIndex = block.index
                            onCursorRectangleChanged: if (activeFocus) Qt.callLater(() => { if (edit && edit.activeFocus) root.reveal(edit) })
                            Keys.onShortcutOverride: (e) => { if (root.undoKey(e)) e.accepted = true }
                            Keys.onPressed: (e) => {
                                const c = root.undoKey(e), plain = !(e.modifiers & ~Qt.KeypadModifier), here = selectionStart === selectionEnd ? cursorPosition : -1
                                e.accepted = true
                                if (c) root.command(c)
                                else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.AltModifier)) root.split()
                                else if (e.key === Qt.Key_Backspace && here === 0) { if (block.index > 0) root.merge(block.index) }
                                else if (e.key === Qt.Key_Delete && here === length) { if (block.index < blocks.count - 1) root.merge(block.index + 1) }
                                else if (plain && (e.key === Qt.Key_Up || e.key === Qt.Key_Down)) e.accepted = root.step(edit, block.index, e.key === Qt.Key_Up ? -1 : 1)
                                else e.accepted = false
                            }
                        }
                    }
                }
            }
            // slide thumbnails
            Rectangle {
                SplitView.preferredWidth: thumbSize.value + 40
                SplitView.minimumWidth: 140
                color: Theme.panel
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0
                    ListView {
                        id: thumbs
                        objectName: "reflowThumbs"
                        Layout.fillWidth: true; Layout.fillHeight: true
                        clip: true; spacing: 8
                        topMargin: 10; bottomMargin: 10
                        model: blocks
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Item {
                            id: thumb
                            required property int index
                            required property int cue
                            required property string group
                            required property color groupColor
                            width: thumbs.width; height: tv.height + 18
                            Rectangle { x: 10; width: 4; height: tv.height; color: thumb.groupColor }
                            SlideView { id: tv; x: 18; width: thumbs.width - 30; height: width * 9 / 16; path: root.path; cue: thumb.cue }
                            Rectangle { anchors.fill: tv; anchors.margins: -2; color: "transparent"; border.color: Theme.select; border.width: root.row === thumb.index ? 2 : 0 }
                            Text { x: 18; y: tv.height + 2; width: tv.width; text: (thumb.index + 1) + (thumb.group ? "  " + thumb.group : ""); textFormat: Text.PlainText; elide: Text.ElideRight; color: Theme.textDim; font.pixelSize: Theme.tiny }
                            MouseArea { anchors.fill: tv; onClicked: root.focusBlock(thumb.index, 0) }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: Theme.footerHeight; color: Theme.toolbar
                        Slider { id: thumbSize; anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter; implicitWidth: 110; from: 120; to: 420; value: 220 }
                    }
                }
            }
        }
    }

    // ponytail: Group, Label and Theme repeat SlideGrid's context menu; share one component when that file is free to edit
    Menu {
        id: slideMenu
        objectName: "reflowMenu"
        onClosed: Qt.callLater(root.refocus)
        Menu {
            id: groupMenu
            title: qsTr("Group")
            MenuRows {
                menu: groupMenu; before: groupEnd
                model: root.groupChoices
                MenuItem { required property var modelData; text: modelData.name.replace(/&/g, "&&"); swatch: modelData.color; onTriggered: root.assignGroup(modelData) }
            }
            MenuSeparator { id: groupEnd }
            MenuItem { text: qsTr("Other…"); onTriggered: newGroup.open() }
        }
        Menu {
            title: qsTr("Label")
            MenuItem { text: qsTr("None"); onTriggered: root.slideOp(() => { SlideOps.setLabel(root.path, blocks.cueAt(root.row), "", "transparent"); return -1 }) }
            Repeater {
                model: Prefs.labels
                MenuItem { required property var modelData; text: modelData.name.replace(/&/g, "&&"); swatch: modelData.color
                           onTriggered: root.slideOp(() => { SlideOps.setLabel(root.path, blocks.cueAt(root.row), modelData.name, modelData.color); return -1 }) }
            }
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
                                   onTriggered: root.slideOp(() => { Themes.apply(root.path, blocks.cueAt(root.row), oneTheme.modelData.path, index, false); return -1 }) }
                    }
                }
            }
        }
        MenuItem { text: qsTr("Transition…"); onTriggered: Screens.openWindow("transitions:cue:" + blocks.cueAt(root.row)) }
    }
    Dialog {
        id: newGroup
        title: qsTr("Other Group")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: groupName.forceActiveFocus()
        onClosed: Qt.callLater(root.refocus)
        TextField { id: groupName; placeholderText: qsTr("Name"); width: 220; onAccepted: newGroup.accept() }
        onAccepted: {   // a new name is also saved in Settings ▸ Groups, as in Show mode
            const name = groupName.text.trim()
            groupName.text = ""
            if (!name) return
            let g = Prefs.groups.find(x => x.name.toLowerCase() === name.toLowerCase())
            if (!g) { g = { uuid: "", name: name, color: "#3E90DF", hotKey: "" }; Prefs.groups = Prefs.groups.concat([g]); g = Prefs.groups.find(x => x.name === name) || g }
            root.assignGroup(g)
        }
    }
}
