import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Preview of one screen + screen picker (SPEC §1.6): enabled Audience/Stage screens, New Windowed Output ▸.
ColumnLayout {
    id: root
    spacing: 0
    property string screenUuid: Screens.firstScreen("audience")
    readonly property var cur: { if (Screens.revision < 0) return undefined; return Screens.screen(screenUuid) }
    readonly property bool stage: cur.type === "stage"
    readonly property var audience: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("audience") }
    readonly property var stages: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("stage") }
    // fall back when the previewed screen is deleted / disabled
    onAudienceChanged: if (!audience.concat(stages).some(s => s.uuid === screenUuid)) screenUuid = Screens.firstScreen("audience") || Screens.firstScreen("stage")

    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: width * 9 / 16
        LayerStack { objectName: "preview"; anchors.fill: parent; visible: !root.stage; screenUuid: root.screenUuid; preview: true }
        StageDisplay { anchors.fill: parent; visible: root.stage; screenUuid: root.screenUuid }
    }
    AbstractButton {
        id: picker
        objectName: "previewScreenPicker"
        Layout.fillWidth: true; Layout.margins: 4
        implicitHeight: 24
        hoverEnabled: true
        background: Rectangle { radius: 4; color: picker.hovered ? Theme.controlHover : Theme.control }
        contentItem: RowLayout {
            Icon { Layout.leftMargin: 6; name: root.stage ? "stage" : "audience"; size: 14; color: Theme.textDim }
            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: root.cur.name || qsTr("No Screen"); color: Theme.text; font.pixelSize: Theme.small; elide: Text.ElideRight }
            Icon { Layout.rightMargin: 4; name: "chevron"; size: 12; color: Theme.textDim }
        }
        onClicked: menu.popup(0, height)
        Menu {
            id: menu
            MenuItem { text: qsTr("Audience"); enabled: false }
            Repeater { model: root.audience; MenuItem { text: "   " + modelData.name; checkable: true; checked: modelData.uuid === root.screenUuid; onTriggered: root.screenUuid = modelData.uuid } }
            MenuItem { text: qsTr("Stage"); enabled: false }
            Repeater { model: root.stages; MenuItem { text: "   " + modelData.name; checkable: true; checked: modelData.uuid === root.screenUuid; onTriggered: root.screenUuid = modelData.uuid } }
            MenuSeparator {}
            Menu {
                title: qsTr("New Windowed Output")
                Repeater { model: root.audience.concat(root.stages); MenuItem { text: modelData.name; onTriggered: Screens.toggleWindowedOutput(modelData.uuid) } }
            }
            MenuItem { text: qsTr("Configure Screens…"); onTriggered: Screens.openWindow("screens") }
        }
    }
}
