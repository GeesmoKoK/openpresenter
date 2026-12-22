import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Toolbar "Looks" popover (SPEC §1.2 #7): look presets (live one checked, click = make live) + Edit Looks…
Popup {
    id: pop
    width: 240
    padding: 6
    background: Rectangle { radius: 8; color: Theme.panel; border.color: "#66000000" }
    contentItem: ColumnLayout {
        spacing: 2
        Text { text: qsTr("Looks"); color: Theme.textDim; font.pixelSize: Theme.tiny; font.bold: true; Layout.leftMargin: 6 }
        Repeater {
            model: Screens.looks
            ItemDelegate {
                objectName: "look_" + index
                Layout.fillWidth: true; implicitHeight: 26
                onClicked: { Screens.makeLookLive(modelData.uuid); pop.close() }
                contentItem: RowLayout {
                    Icon { name: "check"; size: 14; color: Theme.live; opacity: Screens.liveLook === modelData.uuid ? 1 : 0 }
                    Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.name; color: Theme.text; elide: Text.ElideRight }
                }
                background: Rectangle { radius: 4; color: parent.hovered ? Theme.controlHover : "transparent" }
            }
        }
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.separator }
        ItemDelegate {
            Layout.fillWidth: true; implicitHeight: 26
            text: qsTr("Edit Looks…")
            onClicked: { pop.close(); Screens.openWindow("looks") }
            background: Rectangle { radius: 4; color: parent.hovered ? Theme.controlHover : "transparent" }
        }
    }
}
