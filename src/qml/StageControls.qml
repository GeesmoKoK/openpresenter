import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Show Controls ▸ Stage (SPEC §1.7): per stage screen layout picker + Stage Message.
Item {
    id: root
    property string screenSel: Screens.firstScreen("stage")
    readonly property var stageScreens: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("stage") }
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 8
        spacing: 6
        RowLayout {
            ComboBox {
                Layout.fillWidth: true; implicitHeight: 24; font.pixelSize: Theme.small
                model: root.stageScreens.map(s => s.name)
                currentIndex: Math.max(0, root.stageScreens.findIndex(s => s.uuid === root.screenSel))
                onActivated: (i) => root.screenSel = root.stageScreens[i].uuid
            }
            ToolButtonPP { iconName: "edit"; showLabel: false; implicitWidth: 28; implicitHeight: 24; onClicked: Screens.openWindow("stageEditor"); ToolTip.text: qsTr("Edit Layouts… (Ctrl+4)") }
        }
        GridView {
            id: grid
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            cellWidth: width / Math.max(1, Math.floor(width / 140)); cellHeight: cellWidth * 9 / 16 + 20
            model: StageLayouts.layouts
            delegate: Item {
                width: grid.cellWidth; height: grid.cellHeight
                readonly property bool live: { if (Screens.revision < 0) return undefined; return StageLayouts.layoutFor(root.screenSel) === modelData.uuid }
                Rectangle {
                    x: 3; y: 3; width: parent.width - 6; height: (parent.width - 6) * 9 / 16
                    color: "black"; border.color: parent.live ? Theme.live : Theme.separator; border.width: parent.live ? 2 : 1
                    StageView { anchors.fill: parent; anchors.margins: 2; layout: modelData.uuid }
                }
                Text { x: 3; y: parent.height - 17; width: parent.width - 6; textFormat: Text.PlainText; text: modelData.name; color: parent.live ? Theme.text : Theme.textDim; font.pixelSize: Theme.tiny; elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter }
                MouseArea { id: ma; anchors.fill: parent; onClicked: Screens.setStageLayout(root.screenSel, modelData.uuid) }
                ActionDrag {
                    area: ma
                    action: root.screenSel === "" ? undefined : ({ type: "stageLayout", assignments: [{ screen: { target: root.screenSel, targetName: (root.stageScreens.find(s => s.uuid === root.screenSel) || {}).name || "" },
                                                                    layout: { target: modelData.uuid, targetName: modelData.name } }] })
                }
            }
        }
        Text { text: qsTr("Stage Message"); color: Theme.textDim; font.pixelSize: Theme.small }
        RowLayout {
            TextField { id: msg; objectName: "stageMessage"; Layout.fillWidth: true; implicitHeight: 26; placeholderText: qsTr("Message to stage screens"); onAccepted: App.stageMessage = text }
            Button {   // another text typed while one is showing: it takes its place
                readonly property bool hides: App.stageMessage.length > 0 && (msg.text === App.stageMessage || !msg.text.length)
                objectName: "stageMessageButton"
                implicitHeight: 26; text: hides ? qsTr("Hide") : qsTr("Show"); highlighted: App.stageMessage.length > 0; onClicked: App.stageMessage = hides ? "" : msg.text
            }
        }
        Text {
            objectName: "stageMessageUnseen"
            visible: { if (StageLayouts.revision < 0 || Screens.revision < 0) return undefined; return (App.stageMessage.length > 0 || msg.text.length > 0) && !root.stageScreens.some(s => StageLayouts.showsMessage(s.uuid)) }
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.warn; font.pixelSize: Theme.small
            text: qsTr("No stage screen shows it: choose a layout with a Stage Message, or add one to the layout.")
        }
    }
}
