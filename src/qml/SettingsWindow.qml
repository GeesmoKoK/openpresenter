import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Window
import QtMultimedia
import OpenPresenter

// Edit ▸ Settings… (Ctrl+,) — sidebar-tab window, SPEC §4.22. Values persist through Prefs.
ScreensToolWindow {
    id: win
    title: qsTr("Settings")
    width: 860; height: 600
    minimumWidth: 860; minimumHeight: 480
    color: Theme.window
    property int tab: 0
    property int prefsRev: 0   // values set elsewhere (tests, the API, Reset) show at once
    Connections { target: Prefs; function onChanged() { win.prefsRev++ } }
    function openTab(key) { tab = Math.max(0, tabs.findIndex(t => t.k === key)); show(); raise() }
    readonly property var tabs: [
        { k: "general", t: qsTr("General"), i: "gear" }, { k: "screens", t: qsTr("Screens"), i: "audience" },
        { k: "import", t: qsTr("Import"), i: "plus" }, { k: "library", t: qsTr("Library & Media"), i: "library" }, { k: "audio", t: qsTr("Audio"), i: "audio" },
        { k: "network", t: qsTr("Network"), i: "live" }, { k: "sync", t: qsTr("Sync"), i: "reflow" },
        { k: "groups", t: qsTr("Groups"), i: "arrangement" }, { k: "labels", t: qsTr("Labels"), i: "header" }, { k: "advanced", t: qsTr("Advanced"), i: "dots" }]

    Shortcut { sequence: "Esc"; onActivated: win.close() }

    // ---- option rows bound to a Prefs key
    component Section: Label { textFormat: Text.PlainText; color: Theme.textDim; font.pixelSize: Theme.small; font.bold: true; topPadding: 10 }
    component Check: CheckBox {
        property string key; property bool def: false
        checked: { if (win.prefsRev < 0) return false; return Prefs.value(key, def) === true || Prefs.value(key, def) === "true" }
        onToggled: Prefs.setValue(key, checked)
    }
    component Choice: RowLayout {
        property string key; property alias text: l.text; property var options: []; property int def: 0
        Label { id: l; color: Theme.text; Layout.preferredWidth: 200 }
        ComboBox {
            Layout.preferredWidth: 240
            model: parent.options
            currentIndex: { if (win.prefsRev < 0) return 0; return Math.max(0, parent.options.indexOf(Prefs.value(parent.key, parent.options[parent.def]))) }
            onActivated: Prefs.setValue(parent.key, currentText)
        }
    }
    component Field: RowLayout {
        property string key; property alias text: fl.text; property string def: ""; property bool password: false; property string hint
        Label { id: fl; color: Theme.text; Layout.preferredWidth: 200 }
        ShowControlsField {
            Layout.preferredWidth: 240; implicitHeight: 26; font.pixelSize: Theme.body
            value: { if (win.prefsRev < 0) return ""; return Prefs.value(parent.key, parent.def) }
            placeholderText: parent.hint
            echoMode: parent.password ? TextInput.Password : TextInput.Normal
            onEditingFinished: Prefs.setValue(parent.key, text)
        }
    }
    component Number: RowLayout {
        property string key; property alias text: nl.text; property int def: 0; property int from: 0; property int to: 65535
        Label { id: nl; color: Theme.text; Layout.preferredWidth: 200 }
        SpinBox { from: parent.from; to: parent.to; editable: true; textFromValue: (v) => String(v); valueFromText: (t) => parseInt(t) || 0; onValueModified: Prefs.setValue(parent.key, value)
                  value: { if (win.prefsRev < 0) return 0; return Prefs.value(parent.key, parent.def) } }
    }
    component Page: ScrollView {
        objectName: "settingsPage"
        default property alias content: col.data
        contentWidth: availableWidth
        contentHeight: col.height + 2 * col.y
        ColumnLayout { id: col; width: parent.width - 40; x: 20; y: 16; spacing: 6 }
    }
    // name + colour list editor for Groups and Labels
    component ColorList: ColumnLayout {
        id: cl
        property var items: []
        property bool hotKeys: false
        signal edited(var items)
        function update(i, k, v) { const a = items.map(o => Object.assign({}, o)); a[i][k] = v; edited(a) }
        spacing: 4
        Repeater {
            model: cl.items.length   // a number: a click that ends the typing of a name must still find its row
            RowLayout {
                required property int index
                readonly property var modelData: cl.items[index] || ({ name: "", color: "transparent" })
                spacing: 6
                Rectangle { width: 22; height: 22; color: modelData.color; border.color: Theme.separator
                            MouseArea { anchors.fill: parent; onClicked: { colorDlg.target = cl; colorDlg.index = index; colorDlg.selectedColor = modelData.color; colorDlg.open() } } }
                TextField { Layout.preferredWidth: 220; text: modelData.name; color: Theme.text; background: Rectangle { color: Theme.field }
                            onEditingFinished: if (text !== modelData.name) cl.update(index, "name", text) }
                TextField { visible: cl.hotKeys; Layout.preferredWidth: 50; text: modelData.hotKey || ""; maximumLength: 1; placeholderText: qsTr("Key")
                            color: Theme.text; background: Rectangle { color: Theme.field }
                            onEditingFinished: cl.update(index, "hotKey", text.toUpperCase()) }
                ToolButton { text: "▲"; enabled: index > 0; onClicked: { const a = cl.items.slice(); a.splice(index - 1, 0, a.splice(index, 1)[0]); cl.edited(a) } }
                ToolButton { text: "▼"; enabled: index < cl.items.length - 1; onClicked: { const a = cl.items.slice(); a.splice(index + 1, 0, a.splice(index, 1)[0]); cl.edited(a) } }
                ToolButton { text: "✕"; onClicked: { const a = cl.items.slice(); a.splice(index, 1); cl.edited(a) } }
            }
        }
        Button { text: qsTr("Add"); onClicked: cl.edited(cl.items.concat([{ uuid: "", name: qsTr("New"), color: "#3E90DF", hotKey: "" }])) }
    }
    ColorDialog {
        id: colorDlg
        property var target; property int index
        onAccepted: target.update(index, "color", selectedColor)
    }
    FolderDialog { id: folderDlg; property var apply; onAccepted: apply(App.toLocalFile(String(selectedFolder))) }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.preferredWidth: 190; Layout.fillHeight: true; color: Theme.panel
            ListView {
                id: side
                anchors.fill: parent; anchors.topMargin: 8
                model: win.tabs
                delegate: Rectangle {
                    width: side.width; height: 28
                    color: win.tab === index ? Theme.picked : sma.containsMouse ? Theme.panelAlt : "transparent"
                    Icon { id: sic; name: modelData.i; size: 15; x: 12; anchors.verticalCenter: parent.verticalCenter; color: win.tab === index ? "white" : Theme.textDim }
                    Text { anchors.left: sic.right; anchors.leftMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: modelData.t; color: win.tab === index ? "white" : Theme.text; font.pixelSize: Theme.body }
                    MouseArea { id: sma; anchors.fill: parent; hoverEnabled: true; onClicked: win.tab = index }
                }
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }
        StackLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            currentIndex: win.tab

            Page { // General
                Label { text: qsTr("OpenPresenter %1. No account, no crash reports, no usage analytics.").arg(Prefs.version); color: Theme.textDim }
                Section { text: qsTr("Updates") }
                Check { objectName: "autoUpdate"; key: "updates/auto"; def: true; text: qsTr("Automatically check for updates") }
                Label { text: qsTr("Asks GitHub for the latest version when the program opens. Nothing is installed without asking you."); color: Theme.textDim; font.pixelSize: Theme.small }
                Button { text: qsTr("Check Now"); onClicked: Updates.check(true) }
                Section { text: qsTr("Copyright Display") }
                Field { objectName: "ccliLicense"; key: "ccli/license"; text: qsTr("CCLI License Number") }
                Check { key: "ccli/display"; text: qsTr("Display copyright information") }
                Choice { key: "ccli/when"; text: qsTr("Show on"); options: [qsTr("First Slide"), qsTr("Last Slide"), qsTr("First and Last Slides"), qsTr("All Slides")] }
                Field { key: "ccli/template"; text: qsTr("Layout"); def: Prefs.copyrightTemplate }
                Label { text: qsTr("Tokens: {title} {author} {artist} {publisher} {year} {song} {license}. Song details: More ▾ CCLI Editor."); color: Theme.textDim; font.pixelSize: Theme.small }
            }
            Page { // Screens
                Check { key: "screens/enableAtLaunch"; text: qsTr("Enable screens at launch") }
                Check { key: "screens/ignoreBackgroundColors"; text: qsTr("Ignore background colors") }
                Button { text: qsTr("Configure Screens…"); onClicked: Screens.openWindow("screens") }
            }
            Page { // Import
                Section { text: qsTr("Scaling") }
                Choice { objectName: "importScale"; key: "import/fgScale"; text: qsTr("Foreground"); options: [qsTr("Scale to Fit"), qsTr("Scale to Fill"), qsTr("Stretch to Fill")] }
                Choice { key: "import/bgScale"; text: qsTr("Background"); options: [qsTr("Scale to Fit"), qsTr("Scale to Fill"), qsTr("Stretch to Fill")] }
                Check { key: "import/blur"; text: qsTr("Blur fill behind scaled media") }
                Section { text: qsTr("Image") }
                Choice { key: "import/imageLayer"; text: qsTr("Layer"); options: [qsTr("Background"), qsTr("Foreground")] }
                Section { text: qsTr("Video") }
                Choice { key: "import/videoLayer"; text: qsTr("Layer"); options: [qsTr("Background"), qsTr("Foreground")] }
                Choice { key: "import/videoPlayback"; text: qsTr("Playback"); options: [qsTr("By layer (backgrounds loop)"), qsTr("Stop"), qsTr("Loop")] }
                Choice { key: "import/videoEnd"; text: qsTr("End behavior"); options: [qsTr("Stop"), qsTr("Stop on Black"), qsTr("Stop on Clear"), qsTr("Fade to Black"), qsTr("Fade to Clear")] }
                Section { text: qsTr("Audio") }
                Choice { key: "import/audioPlayback"; text: qsTr("Playback"); options: [qsTr("Stop"), qsTr("Loop")] }
                Check { key: "import/audioNext"; text: qsTr("Play next track") }
                Section { text: qsTr("Files") }
                Check { key: "import/overwrite"; text: qsTr("Replace presentations of the same name (the old one goes to the trash)") }
                Check { key: "import/pptBackgrounds"; text: qsTr("PowerPoint: import slide backgrounds") }
            }
            Page { // Library & Media
                Section { text: qsTr("Storage") }
                RowLayout {
                    Label { text: qsTr("Workspace folder"); color: Theme.text; Layout.preferredWidth: 200 }
                    Label { textFormat: Text.PlainText; text: App.proRoot; color: Theme.textDim; elide: Text.ElideMiddle; Layout.preferredWidth: 260 }
                    Button { text: qsTr("Change…"); onClicked: { folderDlg.apply = p => App.proRoot = p; folderDlg.open() } }
                }
                Label { textFormat: Text.PlainText; text: qsTr("Libraries: %1").arg(App.libraries.join(", ")); color: Theme.textDim }
                Section { text: qsTr("Media") }
                Check { key: "media/manage"; def: true; text: qsTr("Manage Media Automatically (copy into the workspace)") }
                RowLayout {
                    Button { objectName: "cleanUpMedia"; text: qsTr("Clean Up Media…"); onClicked: cleanUp.ask() }
                    Label { text: qsTr("Finds media in the workspace that nothing uses"); color: Theme.textDim }
                }
                Label { text: qsTr("Media search paths (used to relink missing files)"); color: Theme.text }
                Repeater {
                    model: DocStore.mediaDirs
                    RowLayout {
                        Label { textFormat: Text.PlainText; text: modelData; color: Theme.textDim; elide: Text.ElideMiddle; Layout.preferredWidth: 400 }
                        ToolButton { text: "✕"; onClicked: { const d = DocStore.mediaDirs.slice(); d.splice(index, 1); DocStore.mediaDirs = d; Prefs.setValue("media/searchPaths", d) } }
                    }
                }
                Button { text: qsTr("Add Search Path…"); onClicked: { folderDlg.apply = p => { const d = DocStore.mediaDirs.concat([p]); DocStore.mediaDirs = d; Prefs.setValue("media/searchPaths", d) }; folderDlg.open() } }
            }
            Page { // Audio
                MediaDevices { id: devices }
                RowLayout {
                    Label { text: qsTr("Output device"); color: Theme.text; Layout.preferredWidth: 200 }
                    ComboBox {
                        Layout.preferredWidth: 300
                        model: [qsTr("System Default")].concat(devices.audioOutputs.map(d => d.description))
                        currentIndex: { if (win.prefsRev < 0) return 0; return Math.max(0, model.indexOf(Prefs.value("audio/output", ""))) }
                        onActivated: Prefs.setValue("audio/output", index === 0 ? "" : currentText)
                    }
                }
                Choice { key: "audio/foregroundMedia"; text: qsTr("Audio when foreground media plays"); options: [qsTr("Ignore"), qsTr("Clear for All Media"), qsTr("Clear for Videos"), qsTr("Pause for All Media"), qsTr("Pause for Videos")] }
            }
            Page { // Network
                Check { key: "network/enabled"; text: qsTr("Enable Network (web control and API)") }
                Field { key: "network/name"; text: qsTr("Network Name"); def: "OpenPresenter" }
                Number { key: "network/port"; text: qsTr("Port"); def: 50001; from: 1024 }
                RowLayout {
                    Label { text: qsTr("Password"); color: Theme.text; Layout.preferredWidth: 200 }
                    TextField { id: netPassword; objectName: "networkPassword"; Layout.preferredWidth: 240; echoMode: TextInput.Password; color: Theme.text; placeholderText: NetworkApi.hasPassword ? qsTr("Set") : qsTr("None"); background: Rectangle { color: Theme.field } }
                    Button { text: qsTr("Set"); enabled: netPassword.text.length > 0; onClicked: { NetworkApi.setPassword(netPassword.text); netPassword.clear() } }
                    Button { text: qsTr("Remove"); visible: NetworkApi.hasPassword; onClicked: NetworkApi.setPassword("") }
                }
                Check { key: "network/lan"; text: qsTr("LAN access: let other computers connect (needs a password)") }
                Label {
                    objectName: "networkState"
                    Layout.fillWidth: true; wrapMode: Text.Wrap; color: NetworkApi.error ? Theme.err : Theme.textDim; font.pixelSize: Theme.small
                    textFormat: Text.PlainText; text: NetworkApi.error ? qsTr("Not running: %1").arg(NetworkApi.error)
                        : !NetworkApi.running ? qsTr("Off.")
                        : NetworkApi.lan ? qsTr("On at %1 for this network. The password and the traffic are not encrypted: use it only on a network you trust.").arg(NetworkApi.url)
                        : qsTr("On at %1, only from this computer.").arg(NetworkApi.url)
                }
                Button { text: qsTr("Open Web Control"); enabled: NetworkApi.running; onClicked: Qt.openUrlExternally(NetworkApi.url) }
            }
            Page { // Sync
                Check { key: "sync/enabled"; text: qsTr("Sync with a shared folder when OpenPresenter starts") }
                RowLayout {
                    Label { text: qsTr("Sync folder"); color: Theme.text; Layout.preferredWidth: 200 }
                    Label { id: syncFolder; textFormat: Text.PlainText; text: win.prefsRev < 0 ? "" : Prefs.value("sync/folder", qsTr("None")); color: Theme.textDim; elide: Text.ElideMiddle; Layout.preferredWidth: 260 }
                    Button { text: qsTr("Choose…"); onClicked: { folderDlg.apply = p => { Prefs.setValue("sync/folder", p) }; folderDlg.open() } }
                }
                Choice { key: "sync/direction"; text: qsTr("Direction"); options: ["both", "up", "down"] }
                Check { key: "sync/Libraries"; def: true; text: qsTr("Libraries") }
                Check { key: "sync/Playlists"; def: true; text: qsTr("Playlists") }
                Check { key: "sync/Media"; def: true; text: qsTr("Media") }
                Check { key: "sync/Templates"; def: true; text: qsTr("Templates") }
                Check { key: "sync/replace"; def: true; text: qsTr("Replace older files") }
                RowLayout {
                    Button { text: qsTr("Sync Now"); onClicked: { const n = Prefs.syncNow(); syncResult.text = n < 0 ? qsTr("Choose a sync folder first") : qsTr("%1 files copied").arg(n) } }
                    Label { id: syncResult; color: Theme.textDim }
                }
            }
            Page { // Groups
                Label { text: qsTr("Global groups offered in every presentation's Group menu and in Reflow."); color: Theme.textDim }
                ColorList { objectName: "groupList"; items: Prefs.groups; hotKeys: true; onEdited: (a) => Prefs.groups = a }
            }
            Page { // Labels
                Label { text: qsTr("Slide labels (name and colour)."); color: Theme.textDim }
                ColorList { items: Prefs.labels; onEdited: (a) => Prefs.labels = a }
            }
            Page { // Advanced
                Check { key: "advanced/suppressAutoStart"; text: qsTr("Suppress auto-start (startup macros)") }
                Button { text: qsTr("Reset All Settings…"); onClicked: resetDlg.open() }
            }
        }
    }
    Dialog {
        id: resetDlg
        anchors.centerIn: parent
        modal: true
        title: qsTr("Reset all settings?")
        standardButtons: Dialog.Reset | Dialog.Cancel
        onReset: { Prefs.resetAll(); close() }
    }

    // lists the files first; they go to the trash, never away for good
    Dialog {
        id: cleanUp
        objectName: "cleanUpDialog"
        property var files: []
        property var skip: ({})
        property bool readable: true
        property var kept: []
        readonly property var chosen: files.filter(f => !skip[f.path]).map(f => f.path)
        function ask() { const r = LibraryOps.unusedMedia(); readable = r.ok; files = r.files; skip = {}; kept = []; open() }
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        title: qsTr("Clean Up Media")
        ColumnLayout {
            spacing: 8
            Label {
                Layout.preferredWidth: 520; wrapMode: Text.Wrap; color: Theme.text
                text: !cleanUp.readable ? qsTr("A document of the workspace could not be read, so it is not certain which media is used. Nothing was changed.")
                    : cleanUp.kept.length ? qsTr("These files could not be moved to the trash and were kept:") + "\n" + cleanUp.kept.join("\n")
                    : cleanUp.files.length ? qsTr("No presentation, playlist, prop, theme or media bin of this workspace uses these files. Move the ticked ones to the trash? Presentations kept outside the workspace were not checked.")
                    : qsTr("Every media file in the workspace is in use.")
            }
            ListView {
                objectName: "cleanUpList"
                visible: cleanUp.files.length > 0 && !cleanUp.kept.length
                Layout.preferredWidth: 520; Layout.preferredHeight: Math.min(contentHeight, 300)
                clip: true
                model: cleanUp.files
                ScrollBar.vertical: ScrollBar {}
                delegate: CheckBox {
                    width: ListView.view.width - 12
                    text: Theme.plain(modelData.name) + "   (" + modelData.size + ")"
                    checked: !cleanUp.skip[modelData.path]
                    onToggled: { const s = Object.assign({}, cleanUp.skip); s[modelData.path] = !checked; cleanUp.skip = s }
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Button { text: cleanUp.files.length && !cleanUp.kept.length ? qsTr("Cancel") : qsTr("Close"); onClicked: cleanUp.close() }
                Button {
                    objectName: "cleanUpTrash"
                    visible: cleanUp.files.length > 0 && !cleanUp.kept.length; enabled: cleanUp.chosen.length > 0
                    text: qsTr("Move %n File(s) to Trash", "", cleanUp.chosen.length)
                    onClicked: { cleanUp.kept = LibraryOps.trashMedia(cleanUp.chosen); if (!cleanUp.kept.length) cleanUp.close() }
                }
            }
        }
    }
}
