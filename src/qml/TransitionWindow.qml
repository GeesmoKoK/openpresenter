import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// Advanced Transitions window (SPEC §3.7). which: "slide" | "media" (globals) | "presentation" | "cue" (uses path/cue)
// | "custom" (edits `value`, {} = follow the global one, and reports it with picked())
// | "props" | "messages" | "bible" (each has one of its own that does not follow the global one).
ScreensToolWindow {
    id: win
    width: 720; height: 480
    title: which === "custom" ? qsTr("Cue Transition") : which === "props" ? qsTr("Props Transition") : which === "messages" ? qsTr("Messages Transition") : which === "bible" ? qsTr("Bible Transition") : which === "cue" && cues.length > 1 ? qsTr("Transitions — %1 slides").arg(cues.length) : which === "cue" && cue >= 0 ? qsTr("Transitions — Slide %1").arg(cue + 1) : qsTr("Transitions")
    readonly property var owner: which === "props" ? Props : which === "messages" ? Messages : which === "bible" ? Bibles : null
    property string which: "slide"
    readonly property SlideRefs slides: SlideRefs { onGone: win.close() }
    readonly property string path: slides.path
    readonly property var cues: slides.cues        // "cue": the slides that get it, the one it was opened on first
    readonly property int cue: slides.cue
    property var value: ({})
    signal picked(var transition)
    readonly property var current: { if (Transitions.revision < 0 || slides.rev < 0) return undefined
        return owner ? owner.transition : which === "custom" ? (value.type ? value : Transitions.media) : which === "media" ? Transitions.media : which === "slide" ? Transitions.slide
             : which === "presentation" ? (Transitions.presentationTransition(path).type ? Transitions.presentationTransition(path) : Transitions.slide)
             : (Transitions.slideTransition(path, cue).type ? Transitions.slideTransition(path, cue) : Transitions.forSlide(path, cue)) }
    property var draft: current
    onCurrentChanged: draft = current
    property string category: qsTr("All")
    readonly property var categories: [qsTr("All"), qsTr("Favorites")].concat([...new Set(Transitions.types.map(t => t.category))])
    readonly property var shown: category === qsTr("Favorites") ? Transitions.favorites.map(f => Object.assign({ name: f.favorite, category: "" }, f))
                               : Transitions.types.filter(t => category === qsTr("All") || t.category === category)
    readonly property bool directional: (Transitions.types.find(t => t.type === draft.type) || {}).directional === true
    function commit(t) {
        draft = t
        if (owner) owner.transition = t
        else if (which === "slide" || which === "media") Transitions.setGlobal(which, t)
        else if (which === "custom") { value = t; picked(t) }
        else if (which === "presentation") Transitions.setPresentationTransition(path, t)
        else cues.forEach(c => Transitions.setSlideTransition(path, c, t))   // EditorOps::changedElsewhere makes it one undo step
    }

    ColorDialog { id: colorDialog; onAccepted: win.commit(Object.assign({}, win.draft, { color: String(selectedColor) })) }
    RowLayout {
        anchors.fill: parent
        spacing: 0
        ColumnLayout {
            Layout.preferredWidth: 220; Layout.fillHeight: true; Layout.margins: 6
            RowLayout {
                Button { text: qsTr("Default"); enabled: win.which !== "slide" && win.which !== "media"; implicitHeight: 24
                         onClicked: win.owner ? win.owner.transition = {} : win.which === "custom" ? (win.value = {}, win.picked({})) : win.which === "presentation" ? Transitions.setPresentationTransition(win.path, ({})) : win.cues.forEach(c => Transitions.setSlideTransition(win.path, c, ({}))) }
                ComboBox { Layout.fillWidth: true; implicitHeight: 24; model: win.categories; onActivated: (i) => win.category = win.categories[i] }
            }
            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                model: win.shown
                delegate: Rectangle {
                    width: ListView.view.width; height: 26;
                    color: win.draft.type === modelData.type ? Theme.picked : "transparent"
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.name; color: Theme.text }
                        Text { textFormat: Text.PlainText; text: modelData.category; color: Theme.textDim; font.pixelSize: Theme.tiny }
                    }
                    MouseArea { anchors.fill: parent; onClicked: win.commit(modelData.favorite ? modelData : Object.assign({}, win.draft, { type: modelData.type, name: modelData.name, duration: win.draft.duration || 0.5 })) }
                }
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 12
            // preview: drag across the box to scrub, click to play
            TransitionHost {
                id: prev
                Layout.fillWidth: true; Layout.preferredHeight: width * 9 / 16; Layout.maximumHeight: 240
                property bool flip: false
                content: flip ? "B" : "A"
                transition: win.draft
                keepOld: true
                delegate: Rectangle {
                    property var content
                    color: content === "A" ? "#2F5D8A" : "#8A3F2F"
                    Text { anchors.centerIn: parent; textFormat: Text.PlainText; text: parent.content || ""; color: "white"; font.pixelSize: 64; font.bold: true }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: prev.flip = !prev.flip
                    onPositionChanged: (m) => { if (pressed) prev.progress = Math.max(0, Math.min(1, m.x / width)) }
                }
            }
            Text { textFormat: Text.PlainText; text: Transitions.label(win.draft); color: Theme.text; font.bold: true }
            ScreensField {
                label: qsTr("Duration")
                Slider { id: d; Layout.fillWidth: true; from: 0.1; to: 5; stepSize: 0.1; enabled: win.draft.type !== "cut"; value: win.draft.duration || 0.5
                         onMoved: win.commit(Object.assign({}, win.draft, { duration: value })) }
                Text { text: d.value.toFixed(1) + " s"; color: Theme.text; font.pixelSize: Theme.small }
            }
            ScreensField {
                visible: win.directional; label: qsTr("Direction")
                ComboBox {
                    Layout.fillWidth: true
                    readonly property var dirs: win.draft.type === "wipe" ? ["left", "right", "up", "down", "topLeft", "topRight", "bottomLeft", "bottomRight"] : ["left", "right", "up", "down"]
                    model: dirs.map(x => ({ left: qsTr("Left"), right: qsTr("Right"), up: qsTr("Up"), down: qsTr("Down"), topLeft: qsTr("Up Left"), topRight: qsTr("Up Right"), bottomLeft: qsTr("Down Left"), bottomRight: qsTr("Down Right") })[x])
                    currentIndex: Math.max(0, dirs.indexOf(win.draft.direction))
                    onActivated: (i) => win.commit(Object.assign({}, win.draft, { direction: dirs[i] }))
                }
            }
            ScreensField {
                visible: win.draft.type === "fade"; label: qsTr("Color")
                Repeater {
                    model: ["#000000", "#FFFFFF", "#3D8EF7", "#E5484D", "#F5A623", "#34C759"]
                    Rectangle {
                        required property string modelData
                        width: 22; height: 22; color: modelData
                        border.width: String(win.draft.color || "#000000").toUpperCase() === modelData.toUpperCase() ? 2 : 1; border.color: border.width > 1 ? Theme.select : Theme.controlPressed
                        MouseArea { anchors.fill: parent; onClicked: win.commit(Object.assign({}, win.draft, { color: parent.modelData })) }
                    }
                }
                Button { implicitHeight: 22; text: qsTr("Other…"); onClicked: { colorDialog.selectedColor = win.draft.color || "black"; colorDialog.open() } }
            }
            Item { Layout.fillHeight: true }
            RowLayout {
                TextField { id: favName; Layout.fillWidth: true; placeholderText: qsTr("Favorite name") }
                Button { implicitHeight: 26; text: qsTr("★ Save Favorite"); onClicked: { Transitions.addFavorite(favName.text || Transitions.label(win.draft), win.draft); favName.text = "" } }
                Button { implicitHeight: 26; text: qsTr("Done"); onClicked: win.close() }
            }
        }
    }
}
