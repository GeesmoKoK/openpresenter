import QtQuick
import OpenPresenter

// The slides a window was opened for. It stays with them when others are added, moved or deleted, and when the file gets another name.
QtObject {
    id: refs
    property string path
    property var cues: []       // where they are now, the one it was opened on first
    readonly property int cue: cues.length ? cues[0] : -1
    property var ids: []
    property int rev: 0         // for bindings that read the file: changes after the positions do
    signal gone()               // all of them were deleted; cue is -1, so a field that is left by closing has nowhere to write

    function set(path, cue, cues) {
        const all = DocStore.cueIds(path)
        refs.path = path
        refs.cues = cue < 0 ? [] : [cue].concat((cues || []).filter(c => c !== cue))
        ids = refs.cues.map(c => all[c])
        ++rev
    }
    readonly property Connections watch: Connections {
        target: DocStore
        function onDocumentRenamed(from, to) { if (refs.path === from) refs.path = to }
        function onDocumentChanged(path) {
            if (path !== refs.path) return
            if (refs.ids.length) {
                const all = DocStore.cueIds(path), left = refs.ids.filter(id => all.indexOf(id) >= 0), now = left.map(id => all.indexOf(id))
                refs.ids = left
                if (now.join() !== refs.cues.join()) refs.cues = now
                if (!left.length) refs.gone()
            }
            ++refs.rev
        }
    }
}
