import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Window
import QtMultimedia
import Ambon

// Edit ▸ Settings… (Ctrl+,) — sidebar-tab window, SPEC §4.22. Values persist through Prefs.
ScreensToolWindow {
    id: win
    title: qsTr("Settings")
    width: 860; height: 600
    minimumWidth: 720; minimumHeight: 480
    color: Theme.window
    property int tab: 0
    readonly property var tabs: [
        { t: qsTr("General"), i: "gear" }, { t: qsTr("Account"), i: "user" }, { t: qsTr("Screens"), i: "audience" },
        { t: qsTr("Import"), i: "plus" }, { t: qsTr("Library & Media"), i: "library" }, { t: qsTr("Audio"), i: "audio" },
        { t: qsTr("Network"), i: "live" }, { t: qsTr("Sync"), i: "reflow" }, { t: qsTr("Integrations"), i: "content" },
        { t: qsTr("Groups"), i: "arrangement" }, { t: qsTr("Labels"), i: "header" }, { t: qsTr("Advanced"), i: "dots" },
        { t: qsTr("Updates"), i: "check" }]

    Shortcut { sequence: "Esc"; onActivated: win.close() }

    // ---- option rows bound to a Prefs key
    component Section: Label { color: Theme.textDim; font.pixelSize: Theme.small; font.bold: true; topPadding: 10 }
    component Check: CheckBox {
        property string key; property bool def: false
        checked: Prefs.value(key, def) === true || Prefs.value(key, def) === "true"
        onToggled: Prefs.setValue(key, checked)
    }
    component Choice: RowLayout {
        property string key; property alias text: l.text; property var options: []; property int def: 0
        Label { id: l; color: Theme.text; Layout.preferredWidth: 200 }
        ComboBox {
            Layout.preferredWidth: 240
            model: parent.options
            currentIndex: Math.max(0, parent.options.indexOf(Prefs.value(parent.key, parent.options[parent.def])))
            onActivated: Prefs.setValue(parent.key, currentText)
        }
    }
    component Field: RowLayout {
        property string key; property alias text: fl.text; property string def: ""; property bool password: false; property string hint
        Label { id: fl; color: Theme.text; Layout.preferredWidth: 200 }
        TextField {
            Layout.preferredWidth: 240
            text: Prefs.value(parent.key, parent.def)
            placeholderText: parent.hint
            echoMode: parent.password ? TextInput.Password : TextInput.Normal
            color: Theme.text; background: Rectangle { color: Theme.control; radius: 4 }
            onEditingFinished: Prefs.setValue(parent.key, text)
        }
    }
    component Number: RowLayout {
        property string key; property alias text: nl.text; property int def: 0; property int from: 0; property int to: 65535
        Label { id: nl; color: Theme.text; Layout.preferredWidth: 200 }
        SpinBox { from: parent.from; to: parent.to; editable: true; value: Prefs.value(parent.key, parent.def); onValueModified: Prefs.setValue(parent.key, value) }
    }
    component Page: ScrollView {
        default property alias content: col.data
        contentWidth: availableWidth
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
            model: cl.items
            RowLayout {
                spacing: 6
                Rectangle { width: 22; height: 22; radius: 4; color: modelData.color; border.color: Theme.separator
                            MouseArea { anchors.fill: parent; onClicked: { colorDlg.target = cl; colorDlg.index = index; colorDlg.selectedColor = modelData.color; colorDlg.open() } } }
                TextField { Layout.preferredWidth: 220; text: modelData.name; color: Theme.text; background: Rectangle { color: Theme.control; radius: 4 }
                            onEditingFinished: if (text !== modelData.name) cl.update(index, "name", text) }
                TextField { visible: cl.hotKeys; Layout.preferredWidth: 50; text: modelData.hotKey || ""; maximumLength: 1; placeholderText: qsTr("Key")
                            color: Theme.text; background: Rectangle { color: Theme.control; radius: 4 }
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
                    color: win.tab === index ? Theme.select : sma.containsMouse ? Theme.panelAlt : "transparent"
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
                Check { key: "general/howIntegrations"; def: true; text: qsTr("Show House of Worship Integrations") }
                Check { key: "general/crashReports"; text: qsTr("Send crash reports") }
                Check { key: "general/analytics"; text: qsTr("Send anonymous usage analytics") }
                Choice { key: "general/language"; text: qsTr("Preferred Language (restart)"); options: ["English", "Español", "Português", "Français", "Deutsch", "한국어", "Norsk", "Čeština", "简体中文", "Русский"] }
                Section { text: qsTr("COPYRIGHT DISPLAY") }
                Field { key: "ccli/license"; text: qsTr("CCLI License Number") }
                Check { key: "ccli/display"; text: qsTr("Display copyright information") }
                Choice { key: "ccli/when"; text: qsTr("Show on"); options: [qsTr("First Slide"), qsTr("Last Slide"), qsTr("First and Last Slides"), qsTr("All Slides")] }
                Field { key: "ccli/template"; text: qsTr("Layout"); def: "“{title}” {artist} © {year} {publisher}  CCLI #{license}" }
            }
            Page { // Account
                Label { color: Theme.text; wrapMode: Text.Wrap; Layout.fillWidth: true
                        text: qsTr("Ambón needs no account or seat. An optional self-hosted cloud workspace can be configured below.") }
                Field { key: "account/server"; text: qsTr("Workspace server"); hint: "https://" }
                Field { key: "account/user"; text: qsTr("User name") }
            }
            Page { // Screens
                Check { key: "screens/enableAtLaunch"; def: true; text: qsTr("Enable screens at launch") }
                Check { key: "screens/performanceStats"; text: qsTr("Show performance statistics on screen") }
                Check { key: "screens/ignoreBackgroundColors"; text: qsTr("Ignore background colors") }
                Choice { key: "screens/clockSource"; text: qsTr("Clock source"); options: [qsTr("System"), qsTr("Screen refresh")] }
                Choice { key: "screens/bitDepth"; text: qsTr("Bit Depth (restart)"); options: [qsTr("Normal (8-bit)"), qsTr("Enhanced (10-bit)")] }
                Button { text: qsTr("Configure Screens…"); onClicked: Screens.openWindow("screens") }
            }
            Page { // Import
                Section { text: qsTr("SCALING") }
                Choice { key: "import/fgScale"; text: qsTr("Foreground"); options: [qsTr("Scale to Fit"), qsTr("Scale to Fill"), qsTr("Stretch to Fill")] }
                Choice { key: "import/bgScale"; text: qsTr("Background"); options: [qsTr("Scale to Fit"), qsTr("Scale to Fill"), qsTr("Stretch to Fill")]; def: 2 }
                Check { key: "import/blur"; text: qsTr("Blur fill behind scaled media") }
                Section { text: qsTr("IMAGE") }
                Choice { key: "import/imageLayer"; text: qsTr("Layer"); options: [qsTr("Background"), qsTr("Foreground")] }
                Choice { key: "import/imageDuration"; text: qsTr("Duration"); options: [qsTr("None"), qsTr("Time"), qsTr("Random")] }
                Number { key: "import/imageSeconds"; text: qsTr("Seconds (min)"); def: 8; to: 3600 }
                Number { key: "import/imageSecondsMax"; text: qsTr("Seconds (max, random)"); def: 15; to: 3600 }
                Section { text: qsTr("VIDEO") }
                Choice { key: "import/videoLayer"; text: qsTr("Layer"); options: [qsTr("Background"), qsTr("Foreground")] }
                Choice { key: "import/videoPlayback"; text: qsTr("Playback"); options: [qsTr("Stop"), qsTr("Loop")] }
                Choice { key: "import/videoEnd"; text: qsTr("End behavior"); options: [qsTr("Stop"), qsTr("Stop on Black"), qsTr("Stop on Clear"), qsTr("Fade to Black"), qsTr("Fade to Clear")] }
                Section { text: qsTr("AUDIO") }
                Choice { key: "import/audioPlayback"; text: qsTr("Playback"); options: [qsTr("Stop"), qsTr("Loop")] }
                Check { key: "import/audioNext"; text: qsTr("Play next track") }
                Section { text: qsTr("FILES") }
                Check { key: "import/overwrite"; text: qsTr("Overwrite same-name media and presentations") }
                Check { key: "import/pptBackgrounds"; text: qsTr("PowerPoint: import slide backgrounds") }
            }
            Page { // Library & Media
                Section { text: qsTr("STORAGE") }
                RowLayout {
                    Label { text: qsTr("Workspace folder"); color: Theme.text; Layout.preferredWidth: 200 }
                    Label { text: App.proRoot; color: Theme.textDim; elide: Text.ElideMiddle; Layout.preferredWidth: 260 }
                    Button { text: qsTr("Change…"); onClicked: { folderDlg.apply = p => App.proRoot = p; folderDlg.open() } }
                }
                Label { text: qsTr("Libraries: %1").arg(App.libraries.join(", ")); color: Theme.textDim }
                Section { text: qsTr("MEDIA") }
                Check { key: "media/manage"; def: true; text: qsTr("Manage Media Automatically (copy into the workspace)") }
                Label { text: qsTr("Media search paths (used to relink missing files)"); color: Theme.text }
                Repeater {
                    model: DocStore.mediaDirs
                    RowLayout {
                        Label { text: modelData; color: Theme.textDim; elide: Text.ElideMiddle; Layout.preferredWidth: 400 }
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
                        currentIndex: Math.max(0, model.indexOf(Prefs.value("audio/output", "")))
                        onActivated: Prefs.setValue("audio/output", index === 0 ? "" : currentText)
                    }
                }
                Choice { key: "audio/sampleRate"; text: qsTr("Sample rate"); options: ["44100", "48000", "96000"]; def: 1 }
                Number { key: "audio/delay"; text: qsTr("Audio delay (ms)"); to: 2000 }
                Choice { key: "audio/presentationBehavior"; text: qsTr("Presentation audio"); options: [qsTr("Play Once"), qsTr("Loop"), qsTr("Play Next")] }
                Choice { key: "audio/announcementBehavior"; text: qsTr("Announcement audio"); options: [qsTr("Play Once"), qsTr("Loop"), qsTr("Play Next")] }
            }
            Page { // Network
                Check { key: "network/enabled"; text: qsTr("Enable Network") }
                Field { key: "network/name"; text: qsTr("Network Name"); def: "Ambón" }
                Number { key: "network/port"; text: qsTr("Port"); def: 50001; from: 1024 }
                Section { text: qsTr("TCP/IP") }
                Check { key: "network/tcp"; text: qsTr("Enable TCP/IP") }
                Number { key: "network/tcpPort"; text: qsTr("TCP/IP port"); def: 50002; from: 1024 }
                Section { text: qsTr("REMOTE") }
                Check { key: "network/remote"; text: qsTr("Enable Remote") }
                Field { key: "network/controllerPassword"; text: qsTr("Controller password"); password: true }
                Field { key: "network/observerPassword"; text: qsTr("Observer password"); password: true }
                Check { key: "network/stageApp"; text: qsTr("Enable Stage App") }
                Field { key: "network/stagePassword"; text: qsTr("Stage App password"); password: true }
                Section { text: qsTr("NETWORK LINK") }
                Check { key: "network/link"; text: qsTr("Enable Network Link") }
                Field { key: "network/linkGroup"; text: qsTr("Group name") }
                Field { key: "network/ndiAdapter"; text: qsTr("NDI preferred network adapter"); hint: qsTr("Automatic") }
            }
            Page { // Sync
                Check { key: "sync/enabled"; text: qsTr("Sync with a shared folder") }
                RowLayout {
                    Label { text: qsTr("Sync folder"); color: Theme.text; Layout.preferredWidth: 200 }
                    Label { id: syncFolder; text: Prefs.value("sync/folder", qsTr("None")); color: Theme.textDim; elide: Text.ElideMiddle; Layout.preferredWidth: 260 }
                    Button { text: qsTr("Choose…"); onClicked: { folderDlg.apply = p => { Prefs.setValue("sync/folder", p); syncFolder.text = p }; folderDlg.open() } }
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
            Page { // Integrations
                Check { key: "integrations/planningCenter"; text: qsTr("Planning Center Online") }
                Check { key: "integrations/songSelect"; text: qsTr("SongSelect (CCLI)") }
                Check { key: "integrations/multiTracks"; text: qsTr("MultiTracks") }
                Check { key: "integrations/resi"; text: qsTr("Resi") }
            }
            Page { // Groups
                Label { text: qsTr("Global groups offered in every presentation's Group menu and in Reflow."); color: Theme.textDim }
                ColorList { items: Prefs.groups; hotKeys: true; onEdited: (a) => Prefs.groups = a }
            }
            Page { // Labels
                Label { text: qsTr("Slide labels (name and colour)."); color: Theme.textDim }
                ColorList { items: Prefs.labels; onEdited: (a) => Prefs.labels = a }
            }
            Page { // Advanced
                Check { key: "advanced/suppressAutoStart"; text: qsTr("Suppress auto-start (startup macros and playlists)") }
                Field { key: "advanced/supportPath"; text: qsTr("Support files path"); hint: App.proRoot }
                Button { text: qsTr("Reset All Settings…"); onClicked: resetDlg.open() }
            }
            Page { // Updates
                Label { text: qsTr("Installed version: %1").arg(Prefs.version); color: Theme.text }
                Check { key: "updates/notify"; def: true; text: qsTr("Notify when updates are available") }
                Choice { key: "updates/channel"; text: qsTr("Update channel"); options: [qsTr("Production"), qsTr("Beta")] }
                Button { text: qsTr("Check for Updates"); enabled: false }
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
}
