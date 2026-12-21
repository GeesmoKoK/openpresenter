import QtQuick
import QtQuick.Controls
import Ambon

// Menu bar (SPEC §2). Windows/Linux shortcut column.
MenuBar {
    id: mb
    signal modeRequested(string mode)
    signal mediaBinToggled()
    signal toggleAudience()
    signal toggleStage()
    signal editCommand(string c)    // Edit/Editor menu items routed to the Presentation Editor
    property bool editMode: false

    Menu {
        title: qsTr("&File")
        Action { text: qsTr("New Presentation…"); shortcut: "Ctrl+N"; onTriggered: { const p = App.newPresentation(qsTr("Untitled")); if (p) App.selectedPath = p } }
        Action { text: qsTr("New Library"); onTriggered: App.createLibrary(qsTr("New Library")) }
        Action { text: qsTr("New Playlist"); onTriggered: App.currentPlaylist = App.createPlaylist(qsTr("Untitled Playlist")) }
        Action { text: qsTr("New Playlist Folder"); onTriggered: App.createPlaylist(qsTr("New Folder"), true) }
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
        Action { text: qsTr("Print…"); shortcut: "Ctrl+P" }
        Action { text: qsTr("Close Window"); shortcut: "Ctrl+W"; onTriggered: Qt.quit() }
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
        Action { text: qsTr("Copy Text Style"); shortcut: "Alt+Ctrl+C" }
        Action { text: qsTr("Paste"); shortcut: "Ctrl+V"; onTriggered: mb.editCommand("paste") }
        Action { text: qsTr("Paste Text Style"); shortcut: "Alt+Shift+V" }
        Action { text: qsTr("Paste and Match Style"); shortcut: "Alt+V" }
        Action { text: qsTr("Duplicate"); shortcut: "Ctrl+D"; onTriggered: mb.editCommand("duplicate") }
        Action { text: qsTr("Delete"); onTriggered: mb.editCommand("delete") }
        MenuSeparator {}
        Action { text: qsTr("Select All"); shortcut: "Ctrl+A"; onTriggered: mb.editCommand("selectAll") }
        Action { text: qsTr("Deselect"); shortcut: "Ctrl+Shift+D"; onTriggered: mb.editCommand("deselect") }
        Action { text: qsTr("Search"); shortcut: "Ctrl+F"; onTriggered: quickSearch.open() }
        MenuSeparator {}
        Action { text: qsTr("Key Mappings…") }
        Action { text: qsTr("Settings…"); shortcut: "Ctrl+,"; onTriggered: { settingsWindow.show(); settingsWindow.raise() } }
    }
    Menu {
        title: qsTr("&Presentation")
        Action { text: qsTr("New Slide"); shortcut: "Ctrl+Shift+N"; enabled: App.selectedPath.length > 0; onTriggered: SlideOps.addSlide(App.selectedPath, "") }
        Action { text: qsTr("Next Slide"); onTriggered: App.next() }
        Action { text: qsTr("Previous Slide"); onTriggered: App.previous() }
        Action { text: qsTr("Next Background"); shortcut: "Alt+Right" }
        Action { text: qsTr("Previous Background"); shortcut: "Alt+Left" }
        MenuSeparator {}
        Action { text: qsTr("Clear All"); onTriggered: App.clearAll() }
        Action { text: qsTr("Clear Slide"); onTriggered: App.clearSlide() }
        Action { text: qsTr("Clear Media"); onTriggered: App.clearMedia() }
        Action { text: qsTr("Clear Props"); onTriggered: App.clearRequested("props") }
        Action { text: qsTr("Clear Audio"); onTriggered: App.clearAudio() }
        Action { text: qsTr("Clear Messages"); onTriggered: App.clearRequested("messages") }
        Action { text: qsTr("Clear Announcements"); onTriggered: App.clearRequested("announcements") }
        Menu {
            title: qsTr("Clear Groups")
            Repeater { model: ClearGroups.list; MenuItem { text: modelData.name; onTriggered: ClearGroups.trigger(modelData.uuid) } }
        }
        Action { text: qsTr("Configure Clear Groups…"); onTriggered: ClearGroups.configure() }
        MenuSeparator {}
        Action { text: qsTr("Show Triggered Presentation"); shortcut: "Ctrl+L"; onTriggered: if (App.livePath) App.selectedPath = App.livePath }
        Action { text: qsTr("Show Triggered Announcements"); shortcut: "Ctrl+Shift+L"; onTriggered: if (Screens.announcementPath) App.selectedPath = Screens.announcementPath }
        Action { text: qsTr("Reveal in Library"); shortcut: "Ctrl+Alt+L" }
        Action { text: qsTr("Show Slide on Stage Screens Only"); shortcut: "Ctrl+0"; checkable: true; enabled: !mb.editMode; checked: Screens.stageOnly; onTriggered: { Screens.stageOnly = checked; checked = Qt.binding(() => Screens.stageOnly) } }
    }
    Menu {
        id: screensMenu
        title: qsTr("&Screens")
        Action { text: qsTr("Show Audience Screens"); checkable: true; checked: Screens.audienceEnabled; onTriggered: { mb.toggleAudience(); checked = Qt.binding(() => Screens.audienceEnabled) } }
        Action { text: qsTr("Show Stage Screens"); checkable: true; checked: Screens.stageEnabled; onTriggered: { mb.toggleStage(); checked = Qt.binding(() => Screens.stageEnabled) } }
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
        Action { text: qsTr("Start Capture") }
        Action { text: qsTr("Capture Settings…") }
        Action { text: qsTr("Test Patterns…"); onTriggered: Screens.openWindow("testPatterns") }
    }
    Menu {
        title: qsTr("&View")
        Action { text: qsTr("Show"); shortcut: "Ctrl+S"; onTriggered: mb.modeRequested("show") }
        Action { text: qsTr("Edit"); shortcut: "Ctrl+E"; onTriggered: mb.modeRequested("edit") }
        Action { text: qsTr("Reflow"); shortcut: "Ctrl+R"; onTriggered: mb.modeRequested("reflow") }
        Action { text: qsTr("Bible"); shortcut: "Ctrl+Alt+B"; enabled: !mb.editMode; onTriggered: mb.modeRequested("bible") }
        MenuSeparator {}
        Action { onTriggered: Actions.showTab("timers"); text: qsTr("Timers"); shortcut: "Ctrl+Shift+C" }
        Action { onTriggered: Actions.showTab("messages"); text: qsTr("Messages"); shortcut: "Ctrl+M" }
        Action { onTriggered: Actions.showTab("props"); text: qsTr("Props"); shortcut: "Ctrl+Shift+P" }
        Action { text: qsTr("Stage"); shortcut: "Alt+S"; onTriggered: Actions.showTab("stage") }
        Action { onTriggered: Actions.showTab("audio"); text: qsTr("Audio Bin") }
        Action { onTriggered: Actions.showTab("macros"); text: qsTr("Macros") }
        MenuSeparator {}
        Action { text: qsTr("Content"); shortcut: "Ctrl+Shift+R" }
        Action { text: qsTr("Media Bin"); shortcut: "Ctrl+Shift+V"; onTriggered: mb.mediaBinToggled() }
        Action { text: qsTr("Calendar"); shortcut: "Ctrl+Alt+C"; onTriggered: CalendarSchedule.openWindow() }
        Action { text: qsTr("Action Palette"); shortcut: "Alt+C" }
        Action { text: qsTr("Timecode") }
        Action { text: qsTr("Test Patterns"); onTriggered: Screens.openWindow("testPatterns") }
        Action { text: qsTr("Web Control") }
    }
    EditorMenu { enabled: mb.editMode; onCommand: (c) => mb.editCommand(c) }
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
        Action { text: qsTr("Ambón Help") }
        Action { text: qsTr("Keyboard Shortcuts") }
        Action { text: qsTr("Release Notes") }
        Action { text: qsTr("Report an Issue…") }
        Action { text: qsTr("API Documentation") }
    }
}
