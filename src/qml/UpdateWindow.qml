import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Help ▸ Check for Updates…, and shown by itself when the start-up check finds a new version.
ScreensToolWindow {
    id: win
    title: qsTr("Software Update")
    width: 520; height: 380
    minimumWidth: 420; minimumHeight: 260
    readonly property string st: Updates.state
    onClosing: Updates.cancel()
    Connections { target: Updates; function onOffered() { win.show(); win.raise() } }
    Shortcut { sequence: "Esc"; onActivated: win.close() }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 16
        spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
            font.pixelSize: Theme.body + 2; font.bold: true
            text: win.st === "checking" ? qsTr("Checking for updates…")
                : win.st === "available" || win.st === "downloading" ? qsTr("OpenPresenter %1 is available. You have %2.").arg(Updates.version).arg(Prefs.version)
                : win.st === "failed" ? Updates.error
                : qsTr("OpenPresenter %1 is the latest version.").arg(Prefs.version)
        }
        ScrollView {
            Layout.fillWidth: true; Layout.fillHeight: true
            visible: win.st === "available" || win.st === "downloading"
            TextArea { readOnly: true; textFormat: TextEdit.PlainText; wrapMode: TextEdit.Wrap; text: Updates.notes; color: Theme.text; background: Rectangle { color: Theme.panelAlt; radius: 4 } }
        }
        Item { Layout.fillHeight: true; visible: !(win.st === "available" || win.st === "downloading") }
        Label {
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textDim; font.pixelSize: Theme.small
            visible: win.st === "available" && Updates.canInstall
            text: qsTr("The program may close to install it. Do not update during a service.")
        }
        ProgressBar { Layout.fillWidth: true; visible: win.st === "downloading"; value: Updates.progress }
        RowLayout {
            Button { visible: win.st === "available"; text: qsTr("Skip This Version"); onClicked: { Updates.skip(); win.close() } }
            Item { Layout.fillWidth: true }
            Button { text: win.st === "downloading" ? qsTr("Cancel") : win.st === "available" ? qsTr("Later") : qsTr("Close"); onClicked: win.st === "downloading" ? Updates.cancel() : win.close() }
            Button {
                objectName: "installUpdate"
                visible: win.st === "available"; highlighted: true
                text: Updates.canInstall ? qsTr("Download and Install") : qsTr("Open Download Page")
                onClicked: Updates.install()
            }
        }
    }
}
