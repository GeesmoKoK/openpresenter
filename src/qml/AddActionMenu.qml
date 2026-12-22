import QtQuick
import OpenPresenter

// Add Action ▸ category ▸ type ▸ target (SPEC §4.17). Each level is made when it is first pointed at, so the slide menu opens
// at once; the targets are read again every time.
Menu {
    id: root
    signal picked(string type, var values, bool form)   // form: something is still missing, open the editor
    title: qsTr("Add Action")
    onAboutToShow: {
        if (count) return
        const names = []
        for (const t of Actions.actionTypes()) if (names.indexOf(t.category) < 0) names.push(t.category)
        for (const n of names) addMenu(category.createObject(root, { title: n, name: n }))
    }

    // what an action of this type can be about: [{label, values, swatch, form}]; null = it needs its form
    function targets(type) {
        const to = (list, key) => list.map(x => ({ label: x[key || "name"], values: { target: x.uuid, targetName: x[key || "name"] }, swatch: x.color }))
        const lists = (list) => list.filter(p => !p.folder).map(p => ({ label: p.name, values: { playlist: p.uuid, playlistName: p.name } }))
        switch (type) {
        case "macro": return to(Macros.allMacros)
        case "prop": return to(Props.allProps)
        case "timer": return to(Timers.list)
        case "message": return to(Messages.list, "title")
        case "look": return to(Screens.looks)
        case "mask": return to([{ uuid: "", name: qsTr("None") }].concat(Screens.masks))
        case "clearGroup": return to(ClearGroups.list).map(x => ({ label: x.label, values: x.values }))
        case "clear": return [[0, qsTr("All")], [1, qsTr("Audio")], [2, qsTr("Media")], [3, qsTr("Live Video")], [4, qsTr("Props")], [5, qsTr("Slide")], [7, qsTr("Messages")], [8, qsTr("Audio Effects")]]
                          .map(l => ({ label: l[1], values: { layer: l[0] } }))
        case "stageLayout": {
            const screens = Screens.screens.filter(s => s.type === "stage"), out = []
            for (const s of screens) for (const l of StageLayouts.layouts)
                out.push({ label: screens.length > 1 ? s.name + " — " + l.name : l.name,
                           values: { assignments: [{ screen: { target: s.uuid, targetName: s.name }, layout: { target: l.uuid, targetName: l.name } }] } })
            return out
        }
        case "slideDestination": return [{ label: qsTr("Stage Only"), values: { slideTarget: 1 } }, { label: qsTr("Stage + Audience"), values: { slideTarget: 2 } }]
        case "capture": return [{ label: qsTr("Start"), values: { start: true } }, { label: qsTr("Stop"), values: { start: false } }]
        case "transport": return [{ label: qsTr("Play"), values: { command: "play" } }, { label: qsTr("Pause"), values: { command: "pause" } }, { label: qsTr("Jump to Time…"), values: { command: "jump" }, form: true }]
        case "videoInput": return LiveVideo.inputs.map((n, i) => ({ label: n.name, values: { inputDevice: n.device, inputName: n.name, inputIndex: i } }))
        case "audioBinPlaylist": return lists(AudioPlaylists.playlists)
        case "mediaBinPlaylist": return lists(MediaPlaylists.playlists)
        case "libraryPlaylist": return lists(App.playlists).map(p => Object.assign(p, {   // and one of its items
            items: [{ label: qsTr("First Item"), values: p.values }].concat(App.itemsOf(p.values.playlist).filter(i => i.kind === "presentation" || i.kind === "cue")
                       .map(i => ({ label: i.name, values: Object.assign({ item: i.uuid, itemName: i.name }, p.values) }))) }))
        }
        return null
    }

    Component {
        id: category
        Menu {
            id: cat
            property string name
            onAboutToShow: {
                if (count) return
                for (const t of Actions.actionTypes()) {
                    if (t.category !== name) continue
                    if (root.targets(t.type)) addMenu(typeMenu.createObject(cat, { title: t.name, type: t.type }))
                    else addItem(formItem.createObject(cat.contentItem, { text: t.name + "…", type: t.type }))
                }
            }
        }
    }
    Component {
        id: typeMenu
        Menu {
            id: one
            property string type
            property var list: []
            property var given: null   // the items of a playlist
            onAboutToShow: {
                const l = given || root.targets(type)
                if (l.length && l[0].items) {
                    while (count) removeMenu(menuAt(0))
                    for (const p of l) addMenu(typeMenu.createObject(one, { title: p.label.replace(/&/g, "&&"), type: type, given: p.items }))
                } else list = l.length ? l : [{ label: qsTr("Nothing to choose yet"), off: true }]
            }
            Repeater {
                model: one.list
                MenuItem {
                    required property var modelData
                    text: modelData.label.replace(/&/g, "&&")
                    swatch: modelData.swatch || "transparent"
                    enabled: !modelData.off
                    onTriggered: root.picked(one.type, modelData.values, modelData.form === true)
                }
            }
        }
    }
    Component { id: formItem; MenuItem { property string type; onTriggered: root.picked(type, {}, true) } }
}
