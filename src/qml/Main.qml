import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import OpenPresenter

ApplicationWindow {
    id: win
    width: 1600; height: 950
    minimumWidth: 1280; minimumHeight: 720
    visible: true
    title: "OpenPresenter" + (App.selectedPath ? " — " + DocStore.name(App.selectedPath) : "")
    onClosing: { leaveField(); grid.finishQuickEdit(); Qt.quit() }   // output windows would otherwise keep the app alive without its operator UI
    color: Theme.window
    font.family: Theme.font
    font.pixelSize: Theme.body
    palette.window: Theme.panel
    palette.windowText: Theme.text
    palette.base: Theme.field
    palette.text: Theme.text
    palette.placeholderText: Theme.textDim
    palette.button: Theme.control
    palette.buttonText: Theme.text
    palette.highlight: Theme.select
    palette.highlightedText: Theme.selectInk
    palette.mid: Theme.controlHover
    palette.light: Theme.controlHover
    palette.dark: Theme.separator

    property string mode: "show"
    property string themePath   // open in the Theme Editor, which is the slide editor on a theme file
    // Every change of mode goes through here: a hidden text field would keep the keyboard, and what is typed in it, unsaved
    function setMode(m) { leaveField(); mode = m }
    function leaveField() { if (typing) contentItem.forceActiveFocus() }
    function editTheme(p) {
        leaveField()
        const all = Themes.themes
        if (!p) p = all.some(t => t.path === themePath) ? themePath : all.length ? all[0].path : Themes.add("")
        themePath = p
        if (p) setMode("theme")
    }

    menuBar: MainMenu {
        background: Rectangle { implicitHeight: 28; color: Theme.window }
        onModeRequested: (m) => win.setMode(m)
        onMediaBinToggled: toolbar.mediaBinOpen = !toolbar.mediaBinOpen
        onToggleAudience: Screens.audienceEnabled = !Screens.audienceEnabled
        onToggleStage: Screens.stageEnabled = !Screens.stageEnabled
        editMode: win.mode === "edit" || win.mode === "theme"
        // the shortcuts of the menu bar also arrive from the tool windows: there they must not edit what is behind
        onEditCommand: (c) => { if (c === "newSlide") { if (editMode) editor.addSlide(); else grid.addSlide(); return } if (!KeyMap.mainFocused) { const w = KeyMap.focusWindow; if (w && w.editCommand) w.editCommand(c); return } if (win.mode === "show" && mediaBin.focused && mediaBin.command(c)) return; if (editMode) editor.command(c); else if (win.mode === "show") grid.command(c); else if (win.mode === "reflow") reflow.command(c) }
        onRevealRequested: { win.setMode("show"); library.reveal(App.selectedPath) }
        onViewModeRequested: (m) => { win.setMode("show"); grid.viewMode = m }
        continuous: grid.continuous
        onContinuousRequested: (on) => { grid.continuous = on; Prefs.setValue("show/continuousPlaylist", on) }
        onAboutRequested: about.open()
        onNewRequested: (what) => { win.requestActivate(); library.askNew(what) }
        onWorkspaceImportRequested: workspaceImport.open(false)
        onPro6ImportRequested: workspaceImport.open(true)
        stepKeys: win.stepKeys
        onStepRequested: (by) => win.step(by)
        onKeyMappingsRequested: keyMappings.show()
        onNetworkSettingsRequested: settingsWindow.openTab("network")
        onCheckRequested: checker.ask(App.currentPlaylist)
        onPrintRequested: printer.ask(App.selectedPath)
        onActionPaletteRequested: palette.show()
    }

    header: TopToolbar {
        id: toolbar
        mode: win.mode
        cue: win.mode === "show" ? grid.currentCue : editor.cue
        cues: win.mode === "show" ? grid.selectedCues : editor.cue >= 0 ? [editor.cue] : []
        onModeRequested: (m) => win.setMode(m)
        onThemeRequested: (p) => win.editTheme(p)
        onMoreRequested: (e) => { if (e === "props") Props.openEditor(); else if (e === "ccli") ccli.show() }
        onSearchRequested: quickSearch.open()
        contentShown: mediaBin.content
        // SPEC §1.2 #5: opens the bin on Content, switches to it if the bin shows a playlist, closes it if Content is shown
        onContentRequested: {
            if (!mediaBinOpen) { mediaBinOpen = true; mediaBin.content = true }
            else if (!mediaBin.content) mediaBin.content = true
            else mediaBinOpen = false
        }
    }

    SplitView {
        id: mainSplit
        anchors { fill: parent; margins: Theme.gutter; topMargin: 0 }
        orientation: Qt.Horizontal
        handle: SplitBar {}

        // left + centre, media bin under both
        SplitView {
            SplitView.fillWidth: true
            orientation: Qt.Vertical
            handle: SplitBar {}

            SplitView {
                SplitView.fillHeight: true
                orientation: Qt.Horizontal
                handle: SplitBar {}
                LibraryPanel { id: library; SplitView.preferredWidth: 240; SplitView.minimumWidth: 160; visible: win.mode === "show" || win.mode === "reflow" }
                Item {
                    SplitView.fillWidth: true
                    StackLayout {
                        anchors.fill: parent
                        currentIndex: ["show", "edit", "reflow", "bible"].indexOf(win.mode === "theme" ? "edit" : win.mode)
                        SlideGrid { id: grid; playlistShown: library.playlistMode; onEditSlide: (cue) => { editor.cue = cue; win.setMode("edit") } }
                        EditorView { id: editor; theme: win.mode === "theme"; path: theme ? win.themePath : App.selectedPath; onThemePicked: (p) => win.editTheme(p) }
                        ReflowView { id: reflow; path: App.selectedPath }
                        BibleView {}
                    }
                    SheetEdge {}
                }
            }
            MediaBin {
                id: mediaBin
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
            SheetEdge {}
        }
    }

    // ---------------------------------------------------------------- outputs (SPEC §4.1; Screens ▸ Configure Screens)
    ScreensOutputs { anchors.fill: parent }
    // library module: import/export dialogs, Quick Search (Ctrl+F), Settings window (Ctrl+,)
    ImportExport { id: porter; reportImports: true }
    SearchWindow { id: quickSearch }
    SettingsWindow { id: settingsWindow }
    UpdateWindow {}
    WorkspaceImportWindow { id: workspaceImport; objectName: "workspaceImport"; visible: false }
    CcliEditor { id: ccli; visible: false }
    KeyMappingsWindow { id: keyMappings; objectName: "keyMappings"; visible: false; menu: win.menuBar }
    HotKeyDialog { id: hotKeys }
    PrintDialog { id: printer }
    PlaylistCheckWindow {
        id: checker
        onPicked: (uuid, item, row) => {
            library.selectPlaylist(uuid)
            win.setMode("show")
            App.selectedItem = item
            Qt.callLater(() => { grid.select(row < 0 ? [] : [row], row); if (row >= 0) grid.showRow(row) })
        }
    }
    ActionPalette { id: palette; objectName: "palette"; visible: false; onPicked: (t) => grid.addAction(t) }
    Binding { target: KeyMap; property: "hotKeysEnabled"; value: win.showKeys }
    Binding { target: KeyMap; property: "commandsEnabled"; value: !win.typing }
    Component.onCompleted: {
        KeyMap.attach(win)
        toolbar.ToolTip.toolTip.contentItem.textFormat = Text.PlainText   // the one tool tip every control shares: names come from files
    }
    Dialog {
        id: about
        title: qsTr("About OpenPresenter")
        anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok
        Label { textFormat: Text.PlainText; text: qsTr("OpenPresenter %1\n\nPresentation software that reads and writes ProPresenter 7 files.\nNot affiliated with the makers of ProPresenter.\n\nWorkspace: %2").arg(Prefs.version).arg(App.proRoot) }
    }
    function openWindowedOutput(kind) { const u = Screens.firstScreen(kind); if (u) Screens.toggleWindowedOutput(u) }

    // ---------------------------------------------------------------- show-mode shortcuts (SPEC §5)
    readonly property bool typing: !!activeFocusItem && activeFocusItem.visible && activeFocusItem.hasOwnProperty("cursorPosition")
    // Next and Previous also go through the verses of the Bible view; the other keys are for the slide view alone
    readonly property bool stepKeys: showKeys || (win.mode === "bible" && App.livePath !== "" && !typing && (KeyMap.mainFocused || KeyMap.outputFocused))
    readonly property bool showKeys: win.mode === "show" && !typing && (KeyMap.mainFocused || KeyMap.outputFocused)   // not from a tool window, whose keys also arrive here
    // Right/Left live in MainMenu (Next/Previous Slide); Space and PgDn/PgUp are what clickers send
    Shortcut { sequence: "Space"; enabled: win.stepKeys; onActivated: win.showKey("PgDown") }
    // a clicker works on while a passage is typed: these keys do nothing in a field
    readonly property bool clicker: stepKeys || (win.mode === "bible" && App.livePath !== "" && KeyMap.mainFocused)
    Shortcut { sequence: "PgDown"; enabled: win.clicker; onActivated: win.showKey("PgDown") }
    Shortcut { sequence: "PgUp"; enabled: win.clicker; onActivated: win.showKey("PgUp") }
    Shortcut { sequence: "Down"; enabled: win.showKeys; onActivated: win.showKey("Down") }
    Shortcut { sequence: "Up"; enabled: win.showKeys; onActivated: win.showKey("Up") }
    Shortcut { sequences: ["Return", "Enter"]; enabled: win.showKeys && !KeyMap.message; onActivated: win.showKey("Return") }
    readonly property bool editing: win.mode === "edit" || win.mode === "reflow"
    Binding { target: App; property: "editing"; value: win.editing }
    function step(by) {
        if (KeyMap.mainFocused && KeyMap.asking()) return
        if (by > 0) App.next(win.mode === "bible"); else App.previous(win.mode === "bible")   // after the last verse no song of the playlist
    }
    function showKey(key) {
        if (KeyMap.mainFocused && KeyMap.asking()) return false
        if (!showKeys && ["Space", "PgDown", "PgUp"].indexOf(key) < 0) return false
        switch (key) {
        case "Space": case "PgDown": step(1); break
        case "PgUp": step(-1); break
        case "Down": library.stepItem(1); break
        case "Up": library.stepItem(-1); break
        case "Return": case "Enter": { const n = KeyMap.takeNumber(); if (n < 0) grid.triggerSelected(); else grid.triggerNumber(n); break }
        default: return false
        }
        return true
    }
    // KeyMap calls it: shortcuts of this window do not hear the keys of an output window
    function outputKey(key) { return stepKeys && (menuBar.press(key) || showKey(key)) }
    Shortcut { sequence: "Delete"; enabled: win.showKeys && KeyMap.mainFocused; onActivated: if (KeyMap.asking()) return; else if (!mediaBin.focused || !mediaBin.command("delete")) grid.command("delete") }
}
