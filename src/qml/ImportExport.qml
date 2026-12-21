import QtQuick
import QtQuick.Dialogs
import Ambon

// File ▸ Import / Export dialogs (SPEC §2.2). Instantiate once per window and call the functions.
Item {
    id: root
    property bool addToPlaylist: false
    property string target    // presentation path, playlist uuid or library name being exported
    signal imported(var paths)

    function importFiles(toPlaylist) { addToPlaylist = !!toPlaylist; importDialog.open() }
    function importPowerPoint(toPlaylist) { addToPlaylist = !!toPlaylist; pptDialog.open() }
    function base(path) { const f = path.split("/").pop(); return f.replace(/\.[^.]*$/, "") }
    function exportPresentation(path) { target = path; proDialog.selectedFile = "file:///" + base(path) + ".pro"; proDialog.open() }
    function exportBundle(path) { target = path; bundleDialog.selectedFile = "file:///" + base(path) + ".probundle"; bundleDialog.open() }
    function exportText(path) { target = path; textDialog.selectedFile = "file:///" + base(path) + ".txt"; textDialog.open() }
    function exportPlaylist(uuid) { target = uuid; playlistDialog.open() }
    function exportLibrary(name) { target = name || App.currentLibrary; folderDialog.open() }

    function finish(paths) {
        if (paths.length) App.selectedPath = paths[paths.length - 1]
        root.imported(paths)
    }

    FileDialog {
        id: importDialog
        title: qsTr("Import")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("All supported files (*.pro *.pro6 *.probundle *.proPlaylist *.proplaylist *.pptx *.txt)"),
                      qsTr("Presentations (*.pro *.pro6)"), qsTr("Bundles (*.probundle)"), qsTr("Playlists (*.proPlaylist *.proplaylist)"),
                      qsTr("PowerPoint (*.pptx)"), qsTr("Text / lyrics (*.txt)"), qsTr("All files (*)")]
        onAccepted: root.finish(LibraryOps.importFiles(selectedFiles.map(String), root.addToPlaylist))
    }
    FileDialog {
        id: pptDialog
        title: qsTr("Import PowerPoint")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("PowerPoint (*.pptx)")]
        onAccepted: root.finish(LibraryOps.importFiles(selectedFiles.map(String), root.addToPlaylist))
    }
    FileDialog {
        id: proDialog
        title: qsTr("Export Presentation")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "pro"
        nameFilters: [qsTr("Presentation (*.pro)")]
        onAccepted: LibraryOps.exportPresentation(root.target, String(selectedFile))
    }
    FileDialog {
        id: bundleDialog
        title: qsTr("Export Bundle")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "probundle"
        nameFilters: [qsTr("Bundle (*.probundle)")]
        onAccepted: LibraryOps.exportBundle(root.target, String(selectedFile))
    }
    FileDialog {
        id: textDialog
        title: qsTr("Export Text")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "txt"
        nameFilters: [qsTr("Text (*.txt)")]
        onAccepted: LibraryOps.exportText(root.target, String(selectedFile))
    }
    FileDialog {
        id: playlistDialog
        title: qsTr("Export Playlist")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "proPlaylist"
        nameFilters: [qsTr("Playlist (*.proPlaylist)")]
        onAccepted: LibraryOps.exportPlaylist(root.target, String(selectedFile))
    }
    FolderDialog {
        id: folderDialog
        title: qsTr("Export Library To")
        onAccepted: LibraryOps.exportLibrary(root.target, String(selectedFolder))
    }
}
