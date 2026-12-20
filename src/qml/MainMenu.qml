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

    Menu {
        title: qsTr("&File")
        Action { text: qsTr("New Presentation…"); shortcut: "Ctrl+N"; onTriggered: { const p = App.newPresentation(qsTr("Untitled")); if (p) App.selectedPath = p } }
        Action { text: qsTr("New Library"); onTriggered: App.createLibrary(qsTr("New Library")) }
        Action { text: qsTr("New Playlist"); onTriggered: App.currentPlaylist = App.createPlaylist(qsTr("Untitled Playlist")) }
        Action { text: qsTr("New Playlist Folder"); onTriggered: App.createPlaylist(qsTr("New Folder"), true) }
        MenuSeparator {}
        Menu {
            title: qsTr("Import")
            Action { text: qsTr("File…"); shortcut: "Ctrl+Shift+I" }
            Action { text: qsTr("PowerPoint…") }
        }
        Menu {
            title: qsTr("Export")
            Action { text: qsTr("Presentation…") }
            Action { text: qsTr("Playlist…") }
            Action { text: qsTr("Library…") }
            Action { text: qsTr("Bundle…") }
        }
        MenuSeparator {}
        Action { text: qsTr("Print…"); shortcut: "Ctrl+P" }
        Action { text: qsTr("Close Window"); shortcut: "Ctrl+W"; onTriggered: Qt.quit() }
        MenuSeparator {}
        Action { text: qsTr("Quit"); shortcut: "Ctrl+Q"; onTriggered: Qt.quit() }
    }
    Menu {
        title: qsTr("&Edit")
        Action { text: qsTr("Undo"); shortcut: "Ctrl+Z" }
        Action { text: qsTr("Redo"); shortcut: "Ctrl+Y" }
        MenuSeparator {}
        Action { text: qsTr("Cut"); shortcut: "Ctrl+X" }
        Action { text: qsTr("Copy"); shortcut: "Ctrl+C" }
        Action { text: qsTr("Copy Text Style"); shortcut: "Alt+Ctrl+C" }
        Action { text: qsTr("Paste"); shortcut: "Ctrl+V" }
        Action { text: qsTr("Paste Text Style"); shortcut: "Alt+Shift+V" }
        Action { text: qsTr("Paste and Match Style"); shortcut: "Alt+V" }
        Action { text: qsTr("Duplicate"); shortcut: "Ctrl+D" }
        Action { text: qsTr("Delete") }
        MenuSeparator {}
        Action { text: qsTr("Select All"); shortcut: "Ctrl+A" }
        Action { text: qsTr("Deselect"); shortcut: "Ctrl+Shift+D" }
        Action { text: qsTr("Search"); shortcut: "Ctrl+F" }
        MenuSeparator {}
        Action { text: qsTr("Key Mappings…") }
        Action { text: qsTr("Settings…"); shortcut: "Ctrl+," }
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
        Action { text: qsTr("Configure Clear Groups…") }
        MenuSeparator {}
        Action { text: qsTr("Show Triggered Presentation"); shortcut: "Ctrl+L"; onTriggered: if (App.livePath) App.selectedPath = App.livePath }
        Action { text: qsTr("Show Triggered Announcements"); shortcut: "Ctrl+Shift+L" }
        Action { text: qsTr("Reveal in Library"); shortcut: "Ctrl+Alt+L" }
        Action { text: qsTr("Show Slide on Stage Screens Only"); shortcut: "Ctrl+0"; checkable: true }
    }
    Menu {
        title: qsTr("&Screens")
        Action { text: qsTr("Show Audience Screens"); onTriggered: mb.toggleAudience() }
        Action { text: qsTr("Show Stage Screens"); onTriggered: mb.toggleStage() }
        MenuSeparator {}
        Action { text: qsTr("Edit Looks…"); shortcut: "Ctrl+Shift+1" }
        Action { text: qsTr("Edit Layouts…"); shortcut: "Ctrl+4" }
        Action { text: qsTr("Configure Screens…"); shortcut: "Ctrl+Alt+1" }
        MenuSeparator {}
        Action { text: qsTr("Start Capture") }
        Action { text: qsTr("Capture Settings…") }
        Action { text: qsTr("Test Patterns…") }
    }
    Menu {
        title: qsTr("&View")
        Action { text: qsTr("Show"); shortcut: "Ctrl+S"; onTriggered: mb.modeRequested("show") }
        Action { text: qsTr("Edit"); shortcut: "Ctrl+E"; onTriggered: mb.modeRequested("edit") }
        Action { text: qsTr("Reflow"); shortcut: "Ctrl+R"; onTriggered: mb.modeRequested("reflow") }
        Action { text: qsTr("Bible"); shortcut: "Ctrl+Alt+B"; onTriggered: mb.modeRequested("bible") }
        MenuSeparator {}
        Action { text: qsTr("Timers"); shortcut: "Ctrl+Shift+C" }
        Action { text: qsTr("Messages"); shortcut: "Ctrl+M" }
        Action { text: qsTr("Props"); shortcut: "Ctrl+Shift+P" }
        Action { text: qsTr("Stage"); shortcut: "Alt+S" }
        Action { text: qsTr("Audio Bin") }
        Action { text: qsTr("Macros") }
        MenuSeparator {}
        Action { text: qsTr("Content"); shortcut: "Ctrl+Shift+R" }
        Action { text: qsTr("Media Bin"); shortcut: "Ctrl+Shift+V"; onTriggered: mb.mediaBinToggled() }
        Action { text: qsTr("Calendar"); shortcut: "Ctrl+Alt+C" }
        Action { text: qsTr("Action Palette"); shortcut: "Alt+C" }
        Action { text: qsTr("Timecode") }
        Action { text: qsTr("Test Patterns") }
        Action { text: qsTr("Web Control") }
    }
    Menu {
        title: qsTr("&Window")
        Action { text: qsTr("Find My Mouse"); shortcut: "Alt+M" }
        Menu {
            title: qsTr("New Windowed Output")
            Action { text: qsTr("Audience"); onTriggered: win.openWindowedOutput("audience") }
            Action { text: qsTr("Stage"); onTriggered: win.openWindowedOutput("stage") }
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
