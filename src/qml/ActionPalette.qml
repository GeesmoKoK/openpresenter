import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// View > Action Palette (SPEC §4.17): every action type by category. Drag one onto a slide, or onto the action list of a
// macro or calendar event; double-click adds it to the selected slide.
ShowControlsWindow {
    id: win
    signal picked(string type)
    property string filter: ""
    width: 260; height: 460
    title: qsTr("Action Palette")
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 8; spacing: 6
        ShowControlsField { Layout.fillWidth: true; placeholderText: qsTr("Search"); onTextChanged: win.filter = text.toLowerCase() }
        ListView {
            id: list
            objectName: "paletteList"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            model: Actions.actionTypes().filter(a => !win.filter || (a.name + " " + a.category).toLowerCase().includes(win.filter))
            section.property: "modelData.category"
            section.delegate: Text { required property string section; textFormat: Text.PlainText; text: section.toUpperCase(); color: Theme.textDim; font.pixelSize: Theme.tiny; font.bold: true; topPadding: 8; bottomPadding: 2 }
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                width: list.width; height: 24; radius: 3
                color: hover.containsMouse ? Theme.highlight : "transparent"
                Text { x: 8; anchors.verticalCenter: parent.verticalCenter; textFormat: Text.PlainText; text: row.modelData.name; color: Theme.text; font.pixelSize: Theme.body }
                Drag.active: hover.drag.active
                Drag.dragType: Drag.Automatic
                Drag.supportedActions: Qt.CopyAction
                Drag.mimeData: ({ "application/x-openpresenter-action": row.modelData.type, "text/plain": row.modelData.name })
                Item { id: ghost }
                MouseArea { id: hover; anchors.fill: parent; hoverEnabled: true; drag.target: ghost; onDoubleClicked: win.picked(row.modelData.type) }
            }
        }
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textDim; font.pixelSize: Theme.tiny; text: qsTr("Drag onto a slide or an action list. Double-click: add to the selected slide.") }
    }
}
