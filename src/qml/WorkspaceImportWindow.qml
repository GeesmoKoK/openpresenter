import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// File ▸ Import ▸ ProPresenter 22 Workspace…: choose the folder, see what is in it, import, read the summary.
// File ▸ Import ▸ ProPresenter 6…: choose the folder or a playlist, which imports it, read the summary.
ScreensToolWindow {
    id: win
    property bool pro6: false
    readonly property bool usable: pro6 || Pp22.available
    title: pro6 ? qsTr("Import From ProPresenter 6") : qsTr("Import ProPresenter 22 Workspace")
    width: 640; height: 640
    minimumWidth: 480; minimumHeight: 420
    readonly property string st: Pp22.state
    property var skip: ({})   // key -> true: not to be imported
    readonly property var chosen: Pp22.found.filter(f => f.count > 0 && !skip[f.key]).map(f => f.key)
    function open(six) {
        if (st === "reading" || st === "importing") { show(); raise(); requestActivate(); return }
        if (pro6 !== six) Pp22.close()
        pro6 = six
        skip = {}
        show(); raise(); requestActivate()
        if (!pro6 && Pp22.available && st === "" && String(Pp22.defaultFolder).length) Pp22.open(String(Pp22.defaultFolder))
    }
    onClosing: Pp22.close()
    Shortcut { sequence: "Esc"; onActivated: win.close() }
    FolderDialog {
        id: folder
        title: qsTr("ProPresenter Workspaces Folder")
        currentFolder: Pp22.defaultFolder
        onAccepted: { win.skip = {}; Pp22.open(String(selectedFolder)) }
    }
    FolderDialog {
        id: folder6
        title: qsTr("ProPresenter 6 Folder")
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        onAccepted: Pp22.importPro6(String(selectedFolder))
    }
    FileDialog {
        id: playlist6
        title: qsTr("ProPresenter 6 Playlist")
        nameFilters: [qsTr("ProPresenter 6 playlists (*.pro6pl *.pro6plx)")]
        onAccepted: Pp22.importPro6(String(selectedFile))
    }
    component Line: Label { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText }
    component Dim: Line { color: Theme.textDim; font.pixelSize: Theme.small }
    component Report: ScrollView {
        property alias text: area.text
        Layout.fillWidth: true
        TextArea { id: area; readOnly: true; textFormat: TextEdit.PlainText; wrapMode: TextEdit.Wrap; color: Theme.text; background: Rectangle { color: Theme.panelAlt; radius: 4 } }
    }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 16
        spacing: 10
        Line {
            objectName: "wsTitle"
            font.pixelSize: Theme.body + 2; font.bold: true
            text: !win.usable ? qsTr("This build of OpenPresenter cannot read ProPresenter 22 workspaces.")
                : win.st === "reading" ? qsTr("Reading the workspace…")
                : win.st === "ready" ? qsTr("Choose what to import.")
                : win.st === "importing" ? qsTr("Importing…")
                : win.st === "done" ? qsTr("The import has finished.")
                : win.st === "failed" ? Pp22.error
                : win.pro6 ? qsTr("Choose a ProPresenter 6 folder or playlist.")
                : qsTr("Choose the folder of your ProPresenter workspaces.")
        }
        Dim {
            visible: !win.usable
            text: qsTr("It was made without the reader for them, which needs Rust (cargo) and Qt SQL when OpenPresenter is built. You can also export a playlist or a library in ProPresenter and import that file.")
        }
        Dim {
            visible: win.pro6 && (win.st === "" || win.st === "failed")
            text: qsTr("Its documents (.pro6) go into the library \"%1\", its playlists (.pro6pl) to your playlists. Nothing you have is replaced: a document with the same name gets a number.").arg(App.currentLibrary)
                + "\n\n" + qsTr("ProPresenter 6 keeps them in two folders. The documents are usually in Documents/ProPresenter6. The playlists are in ~/Library/Application Support/RenewedVision/ProPresenter6/Playlists on a Mac, and in %APPDATA%\\RenewedVision\\ProPresenter6\\PlaylistData on Windows. Import the documents first and then the playlists, or a folder that has both, such as the repository of its Local Sync. OpenPresenter only reads them.")
        }
        Dim {
            visible: !win.pro6 && Pp22.available && (win.st === "" || win.st === "failed")
            text: qsTr("Quit ProPresenter first, so that its last changes are included. The folder is called Workspaces. On Windows it is in %APPDATA%\\RenewedVision\\ProPresenter, on a Mac in ~/Library/Application Support/RenewedVision/ProPresenter. You can also choose the folder of one workspace, or a copy of either. OpenPresenter only reads it.")
        }
        BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: win.st === "reading"; running: visible }

        RowLayout {
            visible: win.st === "ready" && Pp22.workspaces.length > 1
            Label { text: qsTr("Workspace") }
            ComboBox {
                objectName: "wsList"
                Layout.fillWidth: true
                textRole: "label"; valueRole: "path"
                model: Pp22.workspaces.map(w => ({ path: w.path, label: Theme.plain(w.name) + (w.active ? qsTr(" (active)") : "") + (w.cloud ? qsTr(" (Cloud)") : "") }))
                currentIndex: Pp22.workspaces.findIndex(w => w.path === Pp22.workspace)
                onActivated: { win.skip = {}; Pp22.choose(currentValue) }
            }
        }
        ScrollView {
            id: partsView
            visible: win.st === "ready"
            Layout.fillWidth: true; Layout.fillHeight: true
            contentWidth: availableWidth
            GridLayout {
                width: partsView.availableWidth
                columns: 2; columnSpacing: 16; rowSpacing: 0
                Repeater {
                    model: Pp22.found
                    CheckBox {
                        required property var modelData
                        objectName: "ws_" + modelData.key
                        Layout.fillWidth: true; Layout.preferredWidth: 1
                        enabled: modelData.count > 0
                        checked: enabled && !win.skip[modelData.key]
                        text: qsTr("%1: %2").arg(modelData.name).arg(modelData.count)
                        onToggled: { const s = Object.assign({}, win.skip); s[modelData.key] = !checked; win.skip = s }
                    }
                }
            }
        }
        Dim {
            visible: win.st === "ready" && win.chosen.indexOf("media") < 0 && Pp22.found.some(f => f.key === "media" && f.count > 0)
            text: qsTr("Without the media files, slides will use the ones in the ProPresenter folder.")
        }
        Report { visible: win.st === "ready" && Pp22.notes.length > 0; Layout.preferredHeight: 140; text: Pp22.notes }
        Dim { visible: win.st === "ready"; text: qsTr("Nothing you have is replaced: a presentation with the same name gets a number, and your own settings stay as they are.") }

        ProgressBar { Layout.fillWidth: true; visible: win.st === "importing"; value: Pp22.progress }
        Dim { visible: win.st === "importing"; elide: Text.ElideMiddle; wrapMode: Text.NoWrap; text: Pp22.doing }
        Report { objectName: "wsSummary"; visible: win.st === "done"; Layout.fillHeight: true; text: Pp22.summary }
        Item { Layout.fillHeight: true; visible: win.st !== "ready" && win.st !== "done" }

        RowLayout {
            Button {
                visible: win.usable && win.st !== "importing" && win.st !== "reading"
                text: qsTr("Choose Folder…"); onClicked: win.pro6 ? folder6.open() : folder.open()
            }
            Button {
                visible: win.pro6 && win.st !== "importing"
                text: qsTr("Choose Playlist…"); onClicked: playlist6.open()
            }
            Item { Layout.fillWidth: true }
            Button {
                objectName: "wsClose"
                text: win.st === "importing" || win.st === "reading" ? qsTr("Cancel") : qsTr("Close")
                onClicked: win.st === "importing" ? Pp22.cancel() : win.close()
            }
            Button {
                objectName: "wsImport"
                visible: win.st === "ready"; highlighted: true; enabled: win.chosen.length > 0
                text: qsTr("Import"); onClicked: Pp22.start(win.chosen)
            }
        }
    }
}
