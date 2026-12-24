import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// File ▸ Import / Export dialogs (SPEC §2.2). Instantiate once per window and call the functions.
Item {
    id: root
    property bool addToPlaylist: false
    property string target    // presentation path, playlist uuid or library name being exported
    property bool reportImports: false   // set on the one instance that shows import errors
    signal imported(var paths)

    // slides of PowerPoint: with their backgrounds or on one's own. at: place in the playlist; slot: a placeholder they fill
    function bring(files, toPlaylist, at = -1, slot = "") {
        pptx.files = files; pptx.toPlaylist = toPlaylist; pptx.at = at; pptx.slot = slot
        if (files.some(f => /\.pptx$/i.test(f))) pptx.open()
        else pptx.go(true)
    }
    function importFiles(toPlaylist) { addToPlaylist = !!toPlaylist; importDialog.open() }
    function importPowerPoint(toPlaylist) { addToPlaylist = !!toPlaylist; pptDialog.open() }
    function addMedia() { mediaDialog.open() }     // to the current playlist
    function exportPresentation(path) { target = path; proDialog.selectedFile = LibraryOps.saveUrl(path, "pro"); proDialog.open() }
    function exportBundle(path) { target = path; bundleDialog.selectedFile = LibraryOps.saveUrl(path, "probundle"); bundleDialog.open() }
    function exportText(path) { target = path; textDialog.selectedFile = LibraryOps.saveUrl(path, "txt"); textDialog.open() }
    function exportPlaylist(uuid) { target = uuid; playlistDialog.open() }
    function exportLibrary(name) { target = name || App.currentLibrary; folderDialog.open() }

    function finish(paths) {
        if (paths.length) App.selectedPath = paths[paths.length - 1]
        root.imported(paths)
        fonts.ask(paths)
    }

    function report(title, text) { message.title = title; messageText.text = text; message.open() }
    function done(ok) { if (!ok) report(qsTr("Export Failed"), qsTr("The file could not be written.")) }
    // files outside the library/media folders are only packed after the user confirms the list
    function archive(fn, dest, outside) {
        const r = LibraryOps[fn](target, dest, outside)
        if (r.confirm) { confirm.fn = fn; confirm.dest = dest; confirm.files = r.outside; confirm.open(); return }
        const t = []
        if (!r.ok) t.push(qsTr("The file could not be written."))
        if (outside === "skip" && r.outside.length) t.push(qsTr("Left out (outside the library and media folders):") + "\n" + r.outside.join("\n"))
        if (r.rejected.length) t.push(qsTr("Left out (not a readable media or presentation file):") + "\n" + r.rejected.join("\n"))
        if (r.missing.length) t.push(qsTr("Not found:") + "\n" + r.missing.join("\n"))
        if (t.length) report(r.ok ? qsTr("Exported With Files Left Out") : qsTr("Export Failed"), t.join("\n\n"))
    }
    Connections {
        target: LibraryOps
        enabled: root.reportImports
        function onImportFailed(files) { root.report(qsTr("Import Failed"), qsTr("These files could not be imported:") + "\n" + files.join("\n")) }
    }
    FileDialog {
        id: mediaDialog
        title: qsTr("Add Media")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Media files (*.jpg *.jpeg *.png *.gif *.bmp *.webp *.svg *.tif *.tiff *.mp4 *.mov *.m4v *.avi *.mkv *.webm *.mpg *.mpeg *.wmv *.mp3 *.wav *.m4a *.aac *.flac *.ogg *.aif *.aiff *.opus *.wma)")]
        onAccepted: App.addMediaToPlaylist(selectedFiles.map(String))
    }
    component FileList: ScrollView {
        property alias text: body.text
        implicitWidth: 480; implicitHeight: Math.min(body.implicitHeight + 8, 320)
        contentWidth: availableWidth
        Label { id: body; width: parent.width; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText }
    }
    Dialog {
        id: message
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok
        FileList { id: messageText }
    }
    Dialog {
        id: confirm
        property string fn; property string dest; property var files: []
        title: qsTr("Include Files From Other Folders?")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        FileList { text: qsTr("These files are outside the library and media folders. Include only files you recognise:") + "\n\n" + confirm.files.join("\n") }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); onClicked: confirm.close() }
            Button { text: qsTr("Export Without Them"); onClicked: { confirm.close(); root.archive(confirm.fn, confirm.dest, "skip") } }
            Button { text: qsTr("Include"); onClicked: { confirm.close(); root.archive(confirm.fn, confirm.dest, "include") } }
        }
    }

    Dialog {
        id: pptx
        objectName: "pptxBackgrounds"
        property var files: []; property bool toPlaylist: false
        property int at: -1; property string slot
        function go(with_) {
            close()
            const made = LibraryOps.importFiles(files, toPlaylist, with_, at), i = slot && made.length ? App.playlistItems.findIndex(p => p.uuid === slot) : -1
            if (i >= 0) App.removePlaylistItem(i)
            root.finish(made)
        }
        onOpened: withThem.forceActiveFocus()
        title: qsTr("Import PowerPoint")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true; focus: true
        Text { text: qsTr("Bring the slide backgrounds along?"); color: Theme.text }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); onClicked: pptx.close() }
            Button { objectName: "pptxWithout"; text: qsTr("Without Backgrounds"); onClicked: pptx.go(false) }
            Button { id: withThem; objectName: "pptxWith"; text: qsTr("With Backgrounds"); highlighted: true; onClicked: pptx.go(true); Keys.onReturnPressed: pptx.go(true); Keys.onEnterPressed: pptx.go(true) }
        }
    }
    Dialog {
        id: fonts
        objectName: "missingFonts"
        property var paths: []; property var families: []; property var chosen: ({})
        function ask(made) { paths = made; chosen = {}; families = Qt.fontFamilies().length ? LibraryOps.missingFonts(made) : []; if (families.length) open() }   // without any font there is nothing to choose
        function choose(family, to) { const c = Object.assign({}, chosen); if (to) c[family] = to; else delete c[family]; chosen = c }
        onOpened: leave.forceActiveFocus()
        onClosed: families = []
        title: qsTr("Fonts Not Installed")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true; focus: true
        ColumnLayout {
            spacing: 10
            Label { Layout.preferredWidth: 480; wrapMode: Text.Wrap; color: Theme.textDim; font.pixelSize: Theme.small; text: qsTr("The imported presentations use fonts that are not on this computer. Choose others for them, or leave them as they are.") }
            ScrollView {
                Layout.preferredWidth: 480; Layout.preferredHeight: Math.min(rows.implicitHeight, 320)
                contentWidth: availableWidth
                ColumnLayout {
                    id: rows
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: fonts.families
                        RowLayout {
                            id: row
                            required property string modelData
                            Label { Layout.fillWidth: true; text: row.modelData; textFormat: Text.PlainText; elide: Text.ElideRight; color: Theme.text }
                            ComboBox {
                                objectName: "fontFor " + row.modelData
                                Layout.preferredWidth: 240; Layout.rightMargin: 12
                                model: [qsTr("Leave as It Is")].concat(Qt.fontFamilies())
                                Accessible.name: row.modelData
                                onActivated: (i) => fonts.choose(row.modelData, i > 0 ? model[i] : "")
                            }
                        }
                    }
                }
            }
        }
        footer: DialogButtonBox {
            Button { id: leave; objectName: "leaveFonts"; text: qsTr("Leave as They Are"); onClicked: fonts.close(); Keys.onReturnPressed: fonts.close(); Keys.onEnterPressed: fonts.close() }
            Button { objectName: "replaceFonts"; text: qsTr("Replace"); highlighted: true; enabled: Object.keys(fonts.chosen).length > 0; onClicked: { LibraryOps.replaceFonts(fonts.paths, fonts.chosen); fonts.close() } }
        }
    }
    FileDialog {
        id: importDialog
        title: qsTr("Import")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("All supported files (*.pro *.pro6 *.probundle *.proPlaylist *.proplaylist *.pro6pl *.pro6plx *.pptx *.txt)"),
                      qsTr("Presentations (*.pro *.pro6)"), qsTr("Bundles (*.probundle)"), qsTr("Playlists (*.proPlaylist *.proplaylist *.pro6pl *.pro6plx)"),
                      qsTr("PowerPoint (*.pptx)"), qsTr("Text / lyrics (*.txt)"), qsTr("All files (*)")]
        onAccepted: root.bring(selectedFiles.map(String), root.addToPlaylist)
    }
    FileDialog {
        id: pptDialog
        title: qsTr("Import PowerPoint")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("PowerPoint (*.pptx)")]
        onAccepted: root.bring(selectedFiles.map(String), root.addToPlaylist)
    }
    FileDialog {
        id: proDialog
        title: qsTr("Export Presentation")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "pro"
        nameFilters: [qsTr("Presentation (*.pro)")]
        onAccepted: root.done(LibraryOps.exportPresentation(root.target, String(selectedFile)))
    }
    FileDialog {
        id: bundleDialog
        title: qsTr("Export Bundle")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "probundle"
        nameFilters: [qsTr("Bundle (*.probundle)")]
        onAccepted: root.archive("exportBundle", String(selectedFile), "ask")
    }
    FileDialog {
        id: textDialog
        title: qsTr("Export Text")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "txt"
        nameFilters: [qsTr("Text (*.txt)")]
        onAccepted: root.done(LibraryOps.exportText(root.target, String(selectedFile)))
    }
    FileDialog {
        id: playlistDialog
        title: qsTr("Export Playlist")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "proPlaylist"
        nameFilters: [qsTr("Playlist (*.proPlaylist)")]
        onAccepted: root.archive("exportPlaylist", String(selectedFile), "ask")
    }
    FolderDialog {
        id: folderDialog
        title: qsTr("Export Library To")
        onAccepted: LibraryOps.exportLibrary(root.target, String(selectedFolder))
    }
}
