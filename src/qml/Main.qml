import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Ambon

ApplicationWindow {
    id: win
    width: 1600; height: 950
    minimumWidth: 1280; minimumHeight: 720
    visible: true
    title: "Ambón" + (App.selectedPath ? " — " + DocStore.name(App.selectedPath) : "")
    onClosing: Qt.quit()   // output windows would otherwise keep the app alive without its operator UI
    color: Theme.window
    font.family: Theme.font
    font.pixelSize: Theme.body
    palette.window: Theme.panel
    palette.windowText: Theme.text
    palette.base: Theme.control
    palette.text: Theme.text
    palette.placeholderText: Theme.textDim
    palette.button: Theme.control
    palette.buttonText: Theme.text
    palette.highlight: Theme.select
    palette.highlightedText: "white"
    palette.mid: Theme.controlHover
    palette.light: Theme.controlHover
    palette.dark: Theme.separator

    property string mode: "show"

    menuBar: MainMenu {
        onModeRequested: (m) => win.mode = m
        onMediaBinToggled: toolbar.mediaBinOpen = !toolbar.mediaBinOpen
        onToggleAudience: Screens.audienceEnabled = !Screens.audienceEnabled
        onToggleStage: Screens.stageEnabled = !Screens.stageEnabled
        editMode: win.mode === "edit"
        onEditCommand: (c) => { if (win.mode === "edit") editor.command(c) }
    }

    header: TopToolbar {
        id: toolbar
        mode: win.mode
        onModeRequested: (m) => win.mode = m
        onMoreRequested: (e) => { if (e === "props") Props.openEditor() }
        onSearchRequested: quickSearch.open()
    }

    SplitView {
        id: mainSplit
        anchors.fill: parent
        orientation: Qt.Horizontal
        handle: Rectangle { implicitWidth: 1; color: Theme.separator }

        // left + centre, media bin under both
        SplitView {
            SplitView.fillWidth: true
            orientation: Qt.Vertical
            handle: Rectangle { implicitHeight: 1; color: Theme.separator }

            SplitView {
                SplitView.fillHeight: true
                orientation: Qt.Horizontal
                handle: Rectangle { implicitWidth: 1; color: Theme.separator }
                LibraryPanel { SplitView.preferredWidth: 240; SplitView.minimumWidth: 160; visible: win.mode === "show" || win.mode === "reflow" }
                StackLayout {
                    SplitView.fillWidth: true
                    currentIndex: ["show", "edit", "reflow", "bible"].indexOf(win.mode)
                    SlideGrid { id: grid; onEditSlide: (cue) => { editor.cue = cue; win.mode = "edit" } }
                    EditorView { id: editor; path: App.selectedPath }
                    ReflowView { path: App.selectedPath }
                    BibleView {}
                }
            }
            MediaBin {
                SplitView.preferredHeight: 280
                SplitView.minimumHeight: 120
                visible: toolbar.mediaBinOpen && win.mode === "show"
            }
        }

        // right column
        Rectangle {
            SplitView.preferredWidth: 340
            SplitView.minimumWidth: 300
            color: Theme.panel
            visible: win.mode === "show" || win.mode === "bible"
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                PreviewPanel { Layout.fillWidth: true; Layout.preferredHeight: implicitHeight }
                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.separator }
                ShowControls { Layout.fillWidth: true; Layout.fillHeight: true }
            }
        }
    }

    // ---------------------------------------------------------------- outputs (SPEC §4.1; Screens ▸ Configure Screens)
    ScreensOutputs { anchors.fill: parent }
    // library module: import/export dialogs, Quick Search (Ctrl+F), Settings window (Ctrl+,)
    ImportExport { id: porter; reportImports: true }
    SearchWindow { id: quickSearch }
    SettingsWindow { id: settingsWindow }
    Component.onCompleted: { const d = Prefs.value("media/searchPaths", []); if (d && d.length) DocStore.mediaDirs = d }
    function openWindowedOutput(kind) { const u = Screens.firstScreen(kind); if (u) Screens.toggleWindowedOutput(u) }

    // ---------------------------------------------------------------- show-mode shortcuts (SPEC §5)
    readonly property bool showKeys: win.mode === "show" && !(activeFocusItem && activeFocusItem.hasOwnProperty("cursorPosition"))
    Shortcut { sequences: ["Space", "Right", "Down", "PgDown"]; enabled: win.showKeys; onActivated: App.next() }
    Shortcut { sequences: ["Left", "Up", "PgUp"]; enabled: win.showKeys; onActivated: App.previous() }
    Shortcut { sequence: "F1"; onActivated: App.clearAll() }
    Shortcut { sequence: "F2"; onActivated: App.clearSlide() }
    Shortcut { sequence: "F3"; onActivated: App.clearMedia() }
    Shortcut { sequence: "F4"; onActivated: App.clearRequested("props") }
    Shortcut { sequence: "F5"; onActivated: App.clearAudio() }
    Shortcut { sequence: "F6"; onActivated: App.clearRequested("messages") }
    Shortcut { sequence: "F7"; onActivated: App.clearRequested("announcements") }
    Shortcut { sequence: "Ctrl+1"; onActivated: Screens.audienceEnabled = !Screens.audienceEnabled }
    Shortcut { sequence: "Ctrl+2"; onActivated: Screens.stageEnabled = !Screens.stageEnabled }
}
