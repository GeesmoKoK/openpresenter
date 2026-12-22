import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// File > Print…: makes a PDF of the slides; the system's PDF viewer prints it.
Dialog {
    id: dlg
    property string path
    function ask(p) { path = p; failed.text = ""; open() }
    parent: Overlay.overlay; anchors.centerIn: parent; modal: true
    title: qsTr("Print “%1”").arg(path ? Theme.plain(DocStore.name(path)) : "")
    ColumnLayout {
        spacing: 10
        RowLayout {
            Label { text: qsTr("Slides per page"); color: Theme.text }
            ComboBox { id: per; objectName: "printPerPage"; model: [1, 2, 4, 6, 8, 12, 15]; currentIndex: 3 }
        }
        Label { Layout.preferredWidth: 340; wrapMode: Text.Wrap; color: Theme.textDim; font.pixelSize: Theme.small; text: qsTr("The pages open in your PDF viewer. Print them from there.") }
        Label { id: failed; visible: text.length > 0; color: Theme.err }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Button { text: qsTr("Cancel"); onClicked: dlg.close() }
            Button { text: qsTr("Save PDF…"); onClicked: { file.selectedFile = LibraryOps.saveUrl(dlg.path, "pdf"); file.open() } }
            Button { text: qsTr("Open to Print"); highlighted: true; onClicked: if (LibraryOps.print(dlg.path, per.currentValue)) dlg.close(); else failed.text = qsTr("The pages could not be opened.") }
        }
    }
    FileDialog {
        id: file
        fileMode: FileDialog.SaveFile; defaultSuffix: "pdf"; nameFilters: ["PDF (*.pdf)"]
        onAccepted: if (LibraryOps.writePdf(dlg.path, String(selectedFile), per.currentValue)) dlg.close(); else failed.text = qsTr("The file could not be written.")
    }
}
