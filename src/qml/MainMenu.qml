import QtQuick
import QtQuick.Controls
import OpenPresenter

// Menu bar (SPEC §2). Windows/Linux shortcut column.
MenuBar {
    id: mb
    signal modeRequested(string mode)
    signal mediaBinToggled()
    signal toggleAudience()
    signal toggleStage()
    signal editCommand(string c)    // Edit/Editor menu items routed to the Presentation Editor
    property bool editMode: false
    property bool stepKeys: true       // focus not in a text field: Next and Previous apply
    signal stepRequested(int by)

    // Key Mappings: every menu command with its default; mapped ones get their own shortcut.
    property var commands: []
    signal keyMappingsRequested()
    signal printRequested()
    signal checkRequested()
    signal workspaceImportRequested()
    signal pro6ImportRequested()
    property bool continuous: true
    signal continuousRequested(bool on)
    signal networkSettingsRequested()
    signal actionPaletteRequested()
    function collect(menu, prefix, out) {
        for (let i = 0; i < menu.count; ++i) {
            const it = menu.itemAt(i)
            if (!it) continue
            if (it.subMenu) { if (it.subMenu.fixed !== false) collect(it.subMenu, prefix + it.subMenu.title.replace("&", "") + "/", out) }
            else if (it.action) out.push({ id: prefix + it.action.text, def: it.action.shortcut ? KeyMap.normalized(String(it.action.shortcut)) : "", action: it.action, mode: prefix.startsWith(editorMenu.title.replace("&", "") + "/") ? "edit" : it.action.mode || "" })
        }
    }
    function applyKeys() {
        for (const c of commands) { const own = KeyMap.sequence("menu", c.id); c.action.shortcut = own !== undefined ? own : c.def }
    }
    component EditAction: Action { readonly property string mode: "edit"; enabled: mb.editMode }     // Key Mappings: the two never work at the same time
    component ShowAction: Action { readonly property string mode: "show"; enabled: !mb.editMode }
    component LiveAction: Action { readonly property bool live: true }   // runs the show: its shortcut works from output windows too
    function press(sequence) {
        const c = commands.find(c => c.action.live === true && c.action.enabled && c.action.shortcut && KeyMap.normalized(String(c.action.shortcut)) === sequence)
        if (c) c.action.trigger()
        return !!c
    }
    Component.onCompleted: {
        const out = []
        for (let i = 0; i < mb.count; ++i) collect(mb.menuAt(i), mb.menuAt(i).title.replace("&", "") + "/", out)
        commands = out
        applyKeys()
    }
    Connections { target: KeyMap; function onChanged() { mb.applyKeys() } }
    signal revealRequested()
    signal viewModeRequested(string mode)
    signal aboutRequested()
    signal newRequested(string what)

    Menu {
        title: qsTr("&File")
        Action { text: qsTr("New Presentation…"); shortcut: "Ctrl+N"; onTriggered: mb.newRequested("presentation") }
        Action { text: qsTr("New Library"); onTriggered: mb.newRequested("library") }
        Action { text: qsTr("New Playlist"); onTriggered: mb.newRequested("playlist") }
        Action { text: qsTr("New Playlist Folder"); onTriggered: mb.newRequested("folder") }
        Menu {
            id: fromTemplate
            title: qsTr("New Playlist from Template")
            onAboutToShow: templ.model = LibraryOps.playlistTemplates()
            Instantiator {
                id: templ
                model: LibraryOps.playlistTemplates()
                delegate: MenuItem { text: modelData; onTriggered: App.currentPlaylist = LibraryOps.newPlaylistFromTemplate(modelData) }
                onObjectAdded: (i, o) => fromTemplate.insertItem(i, o)
                onObjectRemoved: (i, o) => fromTemplate.removeItem(o)
            }
        }
        MenuSeparator {}
        Menu {
            title: qsTr("Import")
            Action { text: qsTr("File…"); shortcut: "Ctrl+Shift+I"; onTriggered: porter.importFiles(false) }
            Action { text: qsTr("PowerPoint…"); onTriggered: porter.importPowerPoint(false) }
            Action { text: qsTr("ProPresenter 6…"); onTriggered: mb.pro6ImportRequested() }
            Action { text: qsTr("ProPresenter 22 Workspace…"); onTriggered: mb.workspaceImportRequested() }
        }
        Menu {
            title: qsTr("Export")
            Action { text: qsTr("Presentation…"); enabled: App.selectedPath.length > 0; onTriggered: porter.exportPresentation(App.selectedPath) }
            Action { text: qsTr("Playlist…"); enabled: App.currentPlaylist.length > 0; onTriggered: porter.exportPlaylist(App.currentPlaylist) }
            Action { text: qsTr("Library…"); onTriggered: porter.exportLibrary(App.currentLibrary) }
            Action { text: qsTr("Bundle…"); enabled: App.selectedPath.length > 0; onTriggered: porter.exportBundle(App.selectedPath) }
            Action { text: qsTr("Text…"); enabled: App.selectedPath.length > 0; onTriggered: porter.exportText(App.selectedPath) }
        }
        MenuSeparator {}
        Action { text: qsTr("Print…"); shortcut: "Ctrl+P"; enabled: App.selectedPath.length > 0; onTriggered: mb.printRequested() }
        Action { text: qsTr("Check Playlist…"); enabled: App.currentPlaylist.length > 0; onTriggered: mb.checkRequested() }
        Action { text: qsTr("Close Window"); shortcut: "Ctrl+W"; onTriggered: if (!KeyMap.closeFocused()) Qt.quit() }
        MenuSeparator {}
        Action { text: qsTr("Quit"); shortcut: "Ctrl+Q"; onTriggered: Qt.quit() }
    }
    Menu {
        title: qsTr("&Edit")
        Action { text: qsTr("Undo"); shortcut: "Ctrl+Z"; onTriggered: mb.editCommand("undo") }
        Action { text: qsTr("Redo"); shortcut: "Ctrl+Y"; onTriggered: mb.editCommand("redo") }
        MenuSeparator {}
        Action { text: qsTr("Cut"); shortcut: "Ctrl+X"; onTriggered: mb.editCommand("cut") }
        Action { text: qsTr("Copy"); shortcut: "Ctrl+C"; onTriggered: mb.editCommand("copy") }
        EditAction { text: qsTr("Copy Text Style"); shortcut: "Alt+Ctrl+C"; onTriggered: mb.editCommand("copyTextStyle") }
        Action { text: qsTr("Paste"); shortcut: "Ctrl+V"; onTriggered: mb.editCommand("paste") }
        EditAction { text: qsTr("Paste Text Style"); shortcut: "Alt+Shift+V"; onTriggered: mb.editCommand("pasteTextStyle") }
        EditAction { text: qsTr("Paste and Match Style"); shortcut: "Alt+V"; onTriggered: mb.editCommand("pasteMatchStyle") }
        Action { text: qsTr("Duplicate"); shortcut: "Ctrl+D"; onTriggered: mb.editCommand("duplicate") }
        Action { text: qsTr("Delete"); onTriggered: mb.editCommand("delete") }
        MenuSeparator {}
        Action { text: qsTr("Select All"); shortcut: "Ctrl+A"; onTriggered: mb.editCommand("selectAll") }
        Action { text: qsTr("Deselect"); shortcut: "Ctrl+Shift+D"; onTriggered: mb.editCommand("deselect") }
        Action { text: qsTr("Search"); shortcut: "Ctrl+F"; onTriggered: quickSearch.open() }
        MenuSeparator {}
        Action { text: qsTr("Key Mappings…"); onTriggered: mb.keyMappingsRequested() }
        Action { text: qsTr("Settings…"); shortcut: "Ctrl+,"; onTriggered: { settingsWindow.show(); settingsWindow.raise() } }
    }
    Menu {
        title: qsTr("&Presentation")
        Action { text: qsTr("New Slide"); shortcut: "Ctrl+Shift+N"; enabled: App.selectedPath.length > 0; onTriggered: mb.editCommand("newSlide") }
        LiveAction { text: qsTr("Next Slide"); shortcut: "Right"; enabled: mb.stepKeys; onTriggered: mb.stepRequested(1) }
        LiveAction { text: qsTr("Previous Slide"); shortcut: "Left"; enabled: mb.stepKeys; onTriggered: mb.stepRequested(-1) }
        LiveAction { text: qsTr("Next Background"); shortcut: "Alt+Right"; onTriggered: if (KeyMap.outputFocused || (KeyMap.mainFocused && !KeyMap.asking())) MediaPlaylists.step(1) }
        LiveAction { text: qsTr("Previous Background"); shortcut: "Alt+Left"; onTriggered: if (KeyMap.outputFocused || (KeyMap.mainFocused && !KeyMap.asking())) MediaPlaylists.step(-1) }
        MenuSeparator {}
        LiveAction { text: qsTr("Clear All"); shortcut: "F1"; onTriggered: App.clearAll() }
        LiveAction { text: qsTr("Clear Slide"); shortcut: "F2"; onTriggered: App.clearSlide() }
        LiveAction { text: qsTr("Clear Media"); shortcut: "F3"; onTriggered: App.clearMedia() }
        LiveAction { text: qsTr("Clear Props"); shortcut: "F4"; onTriggered: App.clearRequested("props") }
        LiveAction { text: qsTr("Clear Audio"); shortcut: "F5"; onTriggered: App.clearAudio() }
        LiveAction { text: qsTr("Clear Live Video"); onTriggered: App.clearRequested("livevideo") }
        LiveAction { text: qsTr("Clear Messages"); shortcut: "F6"; onTriggered: App.clearRequested("messages") }
        LiveAction { text: qsTr("Clear Announcements"); shortcut: "F7"; onTriggered: App.clearRequested("announcements") }
        Menu {
            title: qsTr("Clear Groups")
            Repeater { model: ClearGroups.list; MenuItem { text: modelData.name; onTriggered: ClearGroups.trigger(modelData.uuid) } }
        }
        Action { text: qsTr("Configure Clear Groups…"); onTriggered: ClearGroups.configure() }
        MenuSeparator {}
        Action { text: qsTr("Show Triggered Presentation"); shortcut: "Ctrl+L"; onTriggered: { mb.Window.window.leaveField(); if (App.playlistView && App.liveItem >= 0) App.selectedItem = App.liveItem; else if (App.livePath) App.selectedPath = App.livePath } }
        Action { text: qsTr("Show Triggered Announcements"); shortcut: "Ctrl+Shift+L"; onTriggered: if (Screens.announcementPath) { mb.Window.window.leaveField(); App.selectedPath = Screens.announcementPath } }
        Action { text: qsTr("Reveal in Library"); shortcut: "Ctrl+Alt+L"; enabled: App.selectedPath.length > 0; onTriggered: mb.revealRequested() }
        Menu {
            title: qsTr("Destination")
            enabled: App.selectedPath.length > 0
            Action { text: qsTr("Presentation"); onTriggered: Screens.setDestination(App.selectedPath, false, App.selectedItem) }
            Action { text: qsTr("Announcements"); onTriggered: Screens.setDestination(App.selectedPath, true, App.selectedItem) }
        }
        Menu {
            title: qsTr("Timeline")
            enabled: App.selectedPath.length > 0
            Action { text: qsTr("Play / Pause"); onTriggered: Timeline.toggle(App.selectedPath) }
            Action { text: qsTr("Record"); onTriggered: Timeline.setRecording(App.selectedPath, !Timeline.state(App.selectedPath).recording) }
            Action { text: qsTr("Go to Beginning"); onTriggered: Timeline.seek(App.selectedPath, 0) }
        }
        ShowAction { text: qsTr("Show Slide on Stage Screens Only"); shortcut: "Ctrl+0"; checkable: true; checked: Screens.stageOnly; onTriggered: { Screens.stageOnly = checked; checked = Qt.binding(() => Screens.stageOnly) } }
    }
    Menu {
        id: screensMenu
        title: qsTr("&Screens")
        Action { text: qsTr("Show Audience Screens"); shortcut: "Ctrl+1"; checkable: true; checked: Screens.audienceEnabled; onTriggered: { mb.toggleAudience(); checked = Qt.binding(() => Screens.audienceEnabled) } }
        Action { text: qsTr("Show Stage Screens"); shortcut: "Ctrl+2"; checkable: true; checked: Screens.stageEnabled; onTriggered: { mb.toggleStage(); checked = Qt.binding(() => Screens.stageEnabled) } }
        MenuSeparator {}
        Menu {
            title: qsTr("Live: %1").arg(Screens.liveLookName)
            Repeater { model: Screens.looks; MenuItem { text: modelData.name; checkable: true; checked: Screens.liveLook === modelData.uuid; onTriggered: Screens.makeLookLive(modelData.uuid) } }
        }
        Action { text: qsTr("Edit Looks…"); shortcut: "Ctrl+Shift+1"; onTriggered: Screens.openWindow("looks") }
        MenuSeparator {}
        Instantiator {   // one submenu per stage screen (a Repeater can't create Menus)
            model: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("stage") }
            onObjectAdded: (i, m) => screensMenu.insertMenu(6 + i, m)
            onObjectRemoved: (i, m) => screensMenu.removeMenu(m)
            Menu {
                id: stageScreenMenu
                required property var modelData
                title: modelData.name
                Repeater { model: StageLayouts.layouts; MenuItem { text: modelData.name; checkable: true; checked: { if (Screens.revision < 0) return undefined; return StageLayouts.layoutFor(stageScreenMenu.modelData.uuid) === modelData.uuid } onTriggered: Screens.setStageLayout(stageScreenMenu.modelData.uuid, modelData.uuid) } }
            }
        }
        Action { text: qsTr("Edit Layouts…"); shortcut: "Ctrl+4"; onTriggered: Screens.openWindow("stageEditor") }
        MenuSeparator {}
        Action { text: qsTr("Configure Screens…"); shortcut: "Ctrl+Alt+1"; onTriggered: Screens.openWindow("screens") }
        MenuSeparator {}
        Action { text: Capture.active ? qsTr("Stop Capture") : qsTr("Start Capture"); onTriggered: Capture.active ? Capture.stop() : Capture.start() }
        Action { text: qsTr("Capture Settings…"); onTriggered: Screens.openWindow("capture") }
        Action { text: qsTr("Test Patterns…"); onTriggered: Screens.openWindow("testPatterns") }
    }
    Menu {
        title: qsTr("&View")
        Action { text: qsTr("Show"); shortcut: "Ctrl+S"; onTriggered: mb.modeRequested("show") }
        Action { text: qsTr("Edit"); shortcut: "Ctrl+E"; onTriggered: mb.modeRequested("edit") }
        Action { text: qsTr("Reflow"); shortcut: "Ctrl+R"; onTriggered: mb.modeRequested("reflow") }
        ShowAction { text: qsTr("Bible"); shortcut: "Ctrl+Alt+B"; onTriggered: mb.modeRequested("bible") }
        MenuSeparator {}
        Action { onTriggered: Actions.showTab("timers"); text: qsTr("Timers"); shortcut: "Ctrl+Shift+C" }
        Action { onTriggered: Actions.showTab("messages"); text: qsTr("Messages"); shortcut: "Ctrl+M" }
        Action { onTriggered: Actions.showTab("props"); text: qsTr("Props"); shortcut: "Ctrl+Shift+P" }
        Action { text: qsTr("Stage"); shortcut: "Alt+S"; onTriggered: Actions.showTab("stage") }
        Action { onTriggered: Actions.showTab("audio"); text: qsTr("Audio Bin") }
        Action { onTriggered: Actions.showTab("macros"); text: qsTr("Macros") }
        MenuSeparator {}
        Menu {
            title: qsTr("Slide View")
            Action { text: qsTr("Grid"); onTriggered: mb.viewModeRequested("grid") }
            Action { text: qsTr("Table"); onTriggered: mb.viewModeRequested("table") }
            Action { text: qsTr("Easy"); onTriggered: mb.viewModeRequested("easy") }
        }
        Action { text: qsTr("Continuous Playlist"); checkable: true; checked: mb.continuous; onTriggered: { mb.continuousRequested(checked); checked = Qt.binding(() => mb.continuous) } }
        Action { text: qsTr("Media Bin"); shortcut: "Ctrl+Shift+V"; onTriggered: mb.mediaBinToggled() }
        ShowAction { text: qsTr("Calendar"); shortcut: "Ctrl+Alt+C"; onTriggered: CalendarSchedule.openWindow() }
        Action { text: qsTr("Action Palette"); shortcut: "Alt+C"; onTriggered: mb.actionPaletteRequested() }
        Action { text: qsTr("Test Patterns"); onTriggered: Screens.openWindow("testPatterns") }
        Action { text: qsTr("Web Control"); onTriggered: NetworkApi.running ? Qt.openUrlExternally(NetworkApi.url) : mb.networkSettingsRequested() }
    }
    EditorMenu { id: editorMenu; enabled: mb.editMode; onCommand: (c) => mb.editCommand(c) }
    Menu {
        title: qsTr("&Window")
        Action { text: qsTr("Find My Mouse"); shortcut: "Alt+M"; onTriggered: Screens.openWindow("findMouse") }
        Menu {
            title: qsTr("New Windowed Output")
            Repeater { model: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("audience").concat(Screens.screensOfType("stage")) }
                       MenuItem { text: modelData.name; onTriggered: Screens.toggleWindowedOutput(modelData.uuid) } }
        }
    }
    Menu {
        title: qsTr("&Help")
        Action { text: qsTr("Keyboard Shortcuts"); onTriggered: mb.keyMappingsRequested() }
        Action { text: qsTr("Check for Updates…"); onTriggered: Updates.check(true) }
        Action { text: qsTr("About OpenPresenter"); onTriggered: mb.aboutRequested() }
    }
}
