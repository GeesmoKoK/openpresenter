import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Actions attached to one slide (SPEC §4.17) and its Go To Next timer (§3.1.4).
ShowControlsWindow {
    id: win
    property string path
    property int cue: -1
    property var cues: [cue]     // the selection it was opened for: they get the same edits
    property var ids: []         // of these slides: they keep them when others are added or deleted
    property int rev: 0
    function follow() {
        const all = DocStore.cueIds(path), own = cue >= 0 ? ids[cues.indexOf(cue)] : "", now = ids.filter(id => all.indexOf(id) >= 0)
        if (!now.length) { cues = []; cue = -1; close(); return }   // a field that is left by closing has no slide to write to
        ids = now
        const to = now.map(id => all.indexOf(id)), at = now.indexOf(own) >= 0 ? all.indexOf(own) : to[0]
        if (at !== cue || to.join() !== cues.join()) { cues = to; cue = at }
    }
    readonly property var next: { if (rev < 0) return ({}); return cue >= 0 ? Actions.goToNext(path, cue) : ({}) }
    function open(path, cue, cues, at) {
        win.path = path; win.cue = cue; win.cues = cues || [cue]
        const all = DocStore.cueIds(path); win.ids = win.cues.map(c => all[c])
        editor.current = at === undefined ? 0 : at
        show(); raise()
    }
    function undoable(f) { EditorOps.beginSlideOp(path); try { f() } finally { EditorOps.endSlideOp() } }
    function saveNext() { if (cue >= 0) undoable(() => win.cues.forEach(c => Actions.setGoToNext(path, c, Number(secs.text) || 0, ["next", "first", "random"][target.currentIndex], afterMedia.checked))) }
    // One change was made to the list of this slide; the others make it to their action that reads the same.
    function save(list) {
        const old = Actions.slideActions(path, cue), same = (a, b) => JSON.stringify(a) === JSON.stringify(b)
        const others = win.cues.filter(c => c !== cue)
        undoable(() => {
            Actions.setSlideActions(path, cue, list)
            if (list.length > old.length) others.forEach(c => Actions.addToSlide(path, c, list[list.length - 1]))
            else if (list.length < old.length) { const gone = old.find((a, i) => !same(a, list[i])); others.forEach(c => Actions.removeFromSlide(path, c, gone)) }
            else {
                const at = list.map((a, i) => i).filter(i => !same(list[i], old[i]))
                if (at.length !== 1) return   // moved up or down: the order is this slide's own
                const was = old[at[0]], now = list[at[0]], changed = {}
                for (const k in now) if (k !== "raw" && k !== "uuid" && !same(now[k], was[k])) changed[k] = now[k]
                others.forEach(c => {
                    const theirs = Actions.slideActions(path, c), i = theirs.findIndex(a => Actions.describe(a) === Actions.describe(was))
                    if (i < 0) return
                    theirs[i] = Object.assign({}, theirs[i], changed)
                    Actions.setSlideActions(path, c, theirs)
                })
            }
        })
    }
    visible: false
    width: 760; height: 440
    title: qsTr("Slide Actions") + " — " + (cues.length > 1 ? qsTr("%1 slides").arg(cues.length) : cue + 1)
    Connections { target: DocStore; function onDocumentChanged(p) { if (p === win.path && win.visible) { win.follow(); win.rev++ } } }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10
        spacing: 8
        RowLayout {
            Text { text: qsTr("Go to Next after"); color: Theme.text; font.pixelSize: Theme.small }
            ShowControlsField { id: secs; objectName: "goToNextSeconds"; implicitWidth: 60; text: win.next.seconds || 0; enabled: !afterMedia.checked; validator: DoubleValidator { bottom: 0 } onEditingFinished: win.saveNext() }
            Text { text: qsTr("seconds (0 = off)"); color: Theme.textDim; font.pixelSize: Theme.small }
            ShowControlsCombo {
                id: target
                implicitWidth: 160
                model: [qsTr("Next Slide"), qsTr("Loop to Beginning"), qsTr("Random Slide")]
                currentIndex: Math.max(0, ["next", "first", "random"].indexOf(win.next.target))
                onActivated: win.saveNext()
            }
            ShowControlsCheck { id: afterMedia; objectName: "goToNextAfterMedia"; text: qsTr("When its video or audio ends"); font.pixelSize: Theme.small; checked: !!win.next.afterMedia; onToggled: win.saveNext() }
        }
        ActionListEditor {
            id: editor
            Layout.fillWidth: true; Layout.fillHeight: true
            actions: { if (win.rev < 0) return []; return win.cue >= 0 ? Actions.slideActions(win.path, win.cue) : [] }
            onEdited: (l) => win.save(l)
        }
        Button { Layout.alignment: Qt.AlignRight; implicitHeight: 24; text: qsTr("Done"); onClicked: win.close() }
    }
}
