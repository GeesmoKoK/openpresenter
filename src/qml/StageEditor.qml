import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import OpenPresenter

// Stage Editor (More ▸ Stage Editor / Screens ▸ Edit Layouts…, Ctrl+4; SPEC §4.10).
ScreensToolWindow {
    id: win
    width: 1240; height: 760
    minimumWidth: 960; minimumHeight: 560
    title: qsTr("Stage Editor")
    property string sel: StageLayouts.layouts.length ? StageLayouts.layouts[0].uuid : ""
    property int elIdx: 0
    readonly property var els: { if (StageLayouts.revision < 0) return undefined; return StageLayouts.elements(win.sel) }
    readonly property var el: elIdx >= 0 && elIdx < els.length ? els[elIdx] : null
    readonly property var timers: { try { return Timers.list } catch (e) { return [] } }
    readonly property var screens: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("audience").concat(Screens.screensOfType("stage")) }
    function set(k, v) { StageLayouts.setElement(win.sel, win.elIdx, k, v) }
    // what the shared Text and Shape tabs work on (see EditorInspector.ed)
    QtObject {
        id: stageObject
        readonly property var props: { if (StageLayouts.revision < 0) return undefined; return StageLayouts.elementProps(win.sel, win.elIdx) }
        readonly property var elements: win.els
        readonly property int editingIndex: -1
        function setProp(k, v) { StageLayouts.setElementProp(win.sel, win.elIdx, k, v) }
    }
    FileDialog {
        id: mediaDialog
        title: qsTr("Choose Media")
        nameFilters: [qsTr("Media (*.png *.jpg *.jpeg *.gif *.bmp *.tif *.tiff *.webp *.heic *.mp4 *.mov *.m4v *.avi *.mkv *.webm)"), qsTr("All files (*)")]
        onAccepted: stageObject.setProp("media.file", selectedFile.toString())
    }
    Connections {   // the layout on show may go with an undo, or another one was changed by it: that is shown then
        target: StageLayouts
        function onRestored(layout) { win.sel = layout; win.elIdx = -1 }   // its objects may stand in another order now
        function onChanged() { if (!StageLayouts.layouts.some(l => l.uuid === win.sel)) win.sel = StageLayouts.layouts.length ? StageLayouts.layouts[0].uuid : "" }
    }
    onSelChanged: elIdx = 0   // same as the initial value: sel is first evaluated inside the el binding

    Shortcut { sequences: [StandardKey.Delete, "Backspace"]; enabled: win.active && win.elIdx >= 0 && !(win.activeFocusItem && win.activeFocusItem.hasOwnProperty("cursorPosition")); onActivated: { StageLayouts.removeElement(win.sel, win.elIdx); win.elIdx = -1 } }

    Menu {
        id: presetMenu
        Repeater { model: StageLayouts.presets; MenuItem { text: modelData.name; onTriggered: win.sel = StageLayouts.addLayout(modelData.id) } }
    }
    Menu {
        id: layoutMenu
        property string target
        MenuItem { text: qsTr("Rename"); onTriggered: renameField.start(layoutMenu.target) }
        MenuItem { text: qsTr("Duplicate"); onTriggered: win.sel = StageLayouts.duplicateLayout(layoutMenu.target) }
        MenuSeparator {}
        MenuItem { text: qsTr("Delete"); enabled: StageLayouts.layouts.length > 1; onTriggered: { StageLayouts.removeLayout(layoutMenu.target); win.sel = StageLayouts.layouts.length ? StageLayouts.layouts[0].uuid : "" } }
    }
    Menu {
        id: objectMenu
        Repeater { model: StageLayouts.objectKinds; MenuItem { text: modelData.name; onTriggered: win.elIdx = StageLayouts.addObject(win.sel, modelData.kind) } }
    }
    Menu {
        id: showMenu
        Repeater {
            model: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("stage") }
            MenuItem { text: modelData.name; checkable: true; checked: StageLayouts.layoutFor(modelData.uuid) === win.sel; onTriggered: Screens.setStageLayout(modelData.uuid, win.sel) }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        focus: true
        // not a Shortcut: the Undo of the main menu would take the key
        function undoKey(e) { return e.matches(StandardKey.Undo) ? "undo" : e.matches(StandardKey.Redo) || (e.key === Qt.Key_Y && e.modifiers === Qt.ControlModifier) ? "redo" : "" }
        Keys.onShortcutOverride: (e) => { if (undoKey(e)) e.accepted = true }
        Keys.onPressed: (e) => { const c = undoKey(e); if (c) { StageLayouts[c](); e.accepted = true } }
        // ---------------------------------------------------------------- layouts
        Rectangle {
            Layout.preferredWidth: 220; Layout.fillHeight: true; color: Theme.panelAlt
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 6
                RowLayout {
                    Text { Layout.fillWidth: true; text: qsTr("Layouts"); color: Theme.textDim; font.bold: true; font.pixelSize: Theme.small }
                    ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 24; implicitHeight: 22; onClicked: presetMenu.popup(); ToolTip.text: qsTr("New Layout") }
                }
                ListView {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    model: StageLayouts.layouts
                    delegate: Rectangle {
                        width: ListView.view.width; height: 92;
                        color: win.sel === modelData.uuid ? Theme.picked : "transparent"
                        StageView { x: 6; y: 6; width: 112; height: 63; layout: modelData.uuid }
                        Text { x: 126; y: 8; width: parent.width - 132; textFormat: Text.PlainText; text: modelData.name; color: Theme.text; wrapMode: Text.Wrap; font.pixelSize: Theme.small }
                        Text {
                            x: 6; y: 72; width: parent.width - 12; elide: Text.ElideRight; color: win.sel === modelData.uuid ? "#DDE" : Theme.textDim; font.pixelSize: Theme.tiny
                            textFormat: Text.PlainText; text: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("stage").filter(s => StageLayouts.layoutFor(s.uuid) === modelData.uuid).map(s => s.name).join(", ") }
                        }
                        MouseArea {
                            anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: (e) => { canvas.forceActiveFocus(); win.sel = modelData.uuid; if (e.button === Qt.RightButton) { layoutMenu.target = modelData.uuid; layoutMenu.popup() } }
                            onDoubleClicked: renameField.start(modelData.uuid)
                        }
                    }
                }
                TextField {
                    id: renameField
                    objectName: "renameBox"
                    visible: false
                    property string target
                    Layout.fillWidth: true
                    function start(u) { target = u; text = StageLayouts.layoutName(u); visible = true; forceActiveFocus(); selectAll() }
                    function done() { if (visible) { visible = false; if (text.trim()) StageLayouts.renameLayout(target, text) } }
                    onAccepted: done()
                    onActiveFocusChanged: if (!activeFocus) done()
                    Keys.onEscapePressed: visible = false
                }
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }

        // ---------------------------------------------------------------- canvas
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 0
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 40; color: Theme.toolbar
                RowLayout {
                    anchors.fill: parent; anchors.margins: 6
                    Button { implicitHeight: 26; objectName: "stageAddObject"; text: qsTr("+ Object"); onClicked: objectMenu.popup() }
                    ToolButtonPP { iconName: "trash"; showLabel: false; implicitWidth: 30; implicitHeight: 26; enabled: win.elIdx >= 0; onClicked: { StageLayouts.removeElement(win.sel, win.elIdx); win.elIdx = -1 } ToolTip.text: qsTr("Delete Object") }
                    Button { implicitHeight: 26; text: qsTr("Bring to Front"); enabled: win.elIdx >= 0; onClicked: { StageLayouts.raiseElement(win.sel, win.elIdx, true); win.elIdx = win.els.length - 1 } }
                    Button { implicitHeight: 26; text: qsTr("Send to Back"); enabled: win.elIdx >= 0; onClicked: { StageLayouts.raiseElement(win.sel, win.elIdx, false); win.elIdx = 0 } }
                    ToolButtonPP { objectName: "stageUndo"; iconName: "undo"; showLabel: false; implicitWidth: 30; implicitHeight: 26; enabled: StageLayouts.canUndo; onClicked: StageLayouts.undo(); ToolTip.text: qsTr("Undo") }
                    ToolButtonPP { iconName: "redo"; showLabel: false; implicitWidth: 30; implicitHeight: 26; enabled: StageLayouts.canRedo; onClicked: StageLayouts.redo(); ToolTip.text: qsTr("Redo") }
                    Item { Layout.fillWidth: true }
                    Text { text: qsTr("Background"); color: Theme.textDim; font.pixelSize: Theme.small }
                    Repeater {
                        model: ["#000000", "#1B1B1C", "#0B2545", "#1F1F2E", "#2B0F0F"]
                        Rectangle { width: 18; height: 18; color: modelData; border.color: Theme.textDisabled; MouseArea { anchors.fill: parent; onClicked: StageLayouts.setBackground(win.sel, modelData) } }
                    }
                }
            }
            Item {
                Layout.fillWidth: true; Layout.fillHeight: true
                MouseArea { anchors.fill: parent; onClicked: { canvas.forceActiveFocus(); win.elIdx = -1 } }
                Item {
                    id: canvas
                    readonly property real k: width / 1920
                    width: Math.min(parent.width - 40, (parent.height - 40) * 16 / 9); height: width * 9 / 16
                    anchors.centerIn: parent
                    StageDisplay { anchors.fill: parent; layout: win.sel; editing: true }
                    Repeater {
                        model: win.els
                        Rectangle {
                            id: box
                            readonly property bool selected: index === win.elIdx
                            property real dx: 0; property real dy: 0; property real dw: 0; property real dh: 0
                            x: (modelData.x + dx) * canvas.k; y: (modelData.y + dy) * canvas.k
                            width: Math.max(8, (modelData.w + dw) * canvas.k); height: Math.max(8, (modelData.h + dh) * canvas.k)
                            rotation: modelData.rotation
                            color: "transparent"
                            border.color: selected ? Theme.canvas : moveArea.containsMouse ? "#80FFFFFF" : "#30FFFFFF"
                            border.width: selected ? 2 : 1
                            MouseArea {
                                id: moveArea
                                anchors.fill: parent; hoverEnabled: true
                                property point start
                                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                onPressed: (m) => { canvas.forceActiveFocus(); win.elIdx = index; start = mapToItem(canvas, m.x, m.y) }
                                onPositionChanged: (m) => { if (!pressed || modelData.locked) return; const p = mapToItem(canvas, m.x, m.y); box.dx = (p.x - start.x) / canvas.k; box.dy = (p.y - start.y) / canvas.k }
                                onReleased: { if (box.dx || box.dy) { const nx = Math.round(modelData.x + box.dx), ny = Math.round(modelData.y + box.dy); box.dx = 0; box.dy = 0; StageLayouts.setElement(win.sel, index, "x", nx); StageLayouts.setElement(win.sel, index, "y", ny) } }
                            }
                            Rectangle {
                                visible: box.selected && !modelData.locked
                                width: 10; height: 10; color: Theme.canvas
                                anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: -5
                                MouseArea {
                                    anchors.fill: parent; anchors.margins: -4
                                    cursorShape: Qt.SizeFDiagCursor
                                    property point start
                                    onPressed: (m) => start = mapToItem(canvas, m.x, m.y)
                                    onPositionChanged: (m) => { const p = mapToItem(canvas, m.x, m.y); box.dw = (p.x - start.x) / canvas.k; box.dh = (p.y - start.y) / canvas.k }
                                    onReleased: { const nw = Math.round(modelData.w + box.dw), nh = Math.round(modelData.h + box.dh); box.dw = 0; box.dh = 0; StageLayouts.setElement(win.sel, index, "w", nw); StageLayouts.setElement(win.sel, index, "h", nh) }
                                }
                            }
                        }
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 42; color: Theme.toolbar
                RowLayout {
                    anchors.fill: parent; anchors.margins: 6
                    Text { text: win.els.length + qsTr(" objects"); color: Theme.textDim; font.pixelSize: Theme.small }
                    Item { Layout.fillWidth: true }
                    Button { implicitHeight: 26; objectName: "stageShow"; text: qsTr("Show ▾"); onClicked: showMenu.popup(); ToolTip.visible: hovered; ToolTip.text: qsTr("Show this layout on a stage screen") }
                    Button { implicitHeight: 26; text: qsTr("Done"); onClicked: win.close() }
                }
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }

        // ---------------------------------------------------------------- inspector
        ColumnLayout {
            Layout.preferredWidth: 300; Layout.maximumWidth: 300; Layout.fillHeight: true
            spacing: 0
            ColumnLayout {
                Layout.fillWidth: true; Layout.margins: 10
                spacing: 6
                visible: win.el !== null
                Text { objectName: "stageKind"; text: win.el ? (StageLayouts.objectKinds.find(k => k.kind === win.el.kind) || { name: win.el.kind }).name : ""; textFormat: Text.PlainText; color: Theme.text; font.bold: true }
                ScreensField { visible: win.el && win.el.kind === "text"; label: qsTr("Content"); TextField { Layout.fillWidth: true; implicitHeight: 24; text: win.el ? win.el.text || "" : ""; onEditingFinished: win.set("text", text) } }
                // data-link options
                Text { text: qsTr("Options"); visible: opts.visible; color: Theme.textDim; font.pixelSize: Theme.tiny; font.bold: true; topPadding: 6 }
                ColumnLayout {
                    id: opts
                    Layout.fillWidth: true
                    visible: win.el && ["stageMessage", "timer", "clock", "screen", "videoCountdown", "audioCountdown"].indexOf(win.el.kind) >= 0 || linkOptions.options.length > 0
                    LinkOptions { id: linkOptions; ed: stageObject }
                    ScreensField { visible: win.el && win.el.kind === "stageMessage"; label: qsTr("Flash"); CheckBox { checked: win.el ? !!win.el.flash : false; onToggled: win.set("flash", checked) } }
                    ScreensField {
                        visible: win.el && win.el.kind === "stageMessage"; label: qsTr("Flash Color")
                        Repeater { model: ["#B00020", "#FF9500", "#FFCC00", "#3D8EF7"]
                            Rectangle { width: 18; height: 18; color: modelData; border.color: win.el && win.el.flashColor && Qt.colorEqual(win.el.flashColor, modelData) ? "white" : "transparent"; border.width: 2
                                        MouseArea { anchors.fill: parent; onClicked: win.set("flashColor", modelData) } } }
                    }
                    ScreensField {
                        visible: win.el && win.el.kind === "timer"; label: qsTr("Timer")
                        ComboBox { Layout.fillWidth: true; implicitHeight: 24; model: [qsTr("None")].concat(win.timers.map(t => t.name))
                                   currentIndex: win.el ? win.timers.findIndex(t => t.name === win.el.timer) + 1 : 0
                                   onActivated: (i) => win.set("timer", i > 0 ? win.timers[i - 1].name : "") }
                    }
                    ScreensField { visible: win.el && ["timer", "videoCountdown", "audioCountdown"].indexOf(win.el.kind) >= 0; label: qsTr("Color Triggers")
                        TextField { Layout.fillWidth: true; implicitHeight: 24; placeholderText: "1:00 yellow, 0:10 red"; text: win.el ? win.el.triggers || "" : ""; onEditingFinished: { win.set("triggers", text); text = Qt.binding(() => win.el ? win.el.triggers || "" : "") } } }
                    TimerFormat { visible: !!stageObject.props["link.timerFormat"]; format: stageObject.props["link.timerFormat"]; onChosen: (unit, style) => win.set("timerFormat." + unit, style) }
                    ScreensField { visible: win.el && win.el.kind === "clock"; label: qsTr("Format"); TextField { Layout.fillWidth: true; implicitHeight: 24; placeholderText: "h:mm:ss AP"; text: win.el ? win.el.format || "" : ""; onEditingFinished: win.set("format", text) } }
                    ScreensField {
                        visible: win.el && win.el.kind === "screen"; label: qsTr("Screen")
                        ComboBox { Layout.fillWidth: true; implicitHeight: 24; model: win.screens.map(s => s.name)
                                   currentIndex: win.el ? Math.max(0, win.screens.findIndex(s => s.uuid === win.el.screen)) : 0
                                   onActivated: (i) => win.set("screen", win.screens[i].uuid) }
                    }
                }
            }
            EditorInspector {
                objectName: "stageInspector"
                Layout.fillWidth: true; Layout.fillHeight: true
                visible: win.el !== null
                stage: true
                ed: stageObject
                onOpenMediaFile: mediaDialog.open()
            }
            Item { visible: win.el === null; Layout.fillHeight: true }
        }
    }
}
