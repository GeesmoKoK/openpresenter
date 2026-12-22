import QtQuick
import QtQuick.Controls
import OpenPresenter

// The Video Inputs playlist of the Media Bin: click = on air on the Video Input layer; the eye previews an input.
GridView {
    id: grid
    objectName: "liveVideoGrid"
    property real thumb: 150
    clip: true
    leftMargin: 8; topMargin: 8
    cellWidth: thumb + 8; cellHeight: thumb * 9 / 16 + 26
    model: LiveVideo.inputs
    ScrollBar.vertical: ScrollBar {}
    delegate: Item {
        id: cell
        required property var modelData
        readonly property bool live: LiveVideo.live === modelData.uuid
        width: grid.cellWidth; height: grid.cellHeight
        Drag.dragType: Drag.Automatic
        Drag.active: dragger.active
        Drag.supportedActions: Qt.CopyAction
        Drag.mimeData: ({ "application/x-openpresenter-input": modelData.uuid })
        Rectangle {
            id: th
            width: grid.thumb; height: grid.thumb * 9 / 16
            color: "black"
            border.width: cell.live ? 3 : 0; border.color: Theme.live
            LiveVideoPicture { anchors.fill: parent; anchors.margins: th.border.width; visible: cell.modelData.running; uuid: cell.modelData.running ? cell.modelData.uuid : "" }
            Icon { visible: !cell.modelData.running; anchors.centerIn: parent; name: "livevideo"; size: 28; color: cell.modelData.color }
            Text {
                visible: cell.modelData.error.length > 0 || !cell.modelData.supported
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 4 }
                textFormat: Text.PlainText; text: cell.modelData.error || qsTr("Not supported here"); color: Theme.err; font.pixelSize: Theme.tiny; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
            }
        }
        Text { anchors.top: th.bottom; anchors.topMargin: 3; width: grid.thumb; textFormat: Text.PlainText; text: cell.modelData.name; color: Theme.text; font.pixelSize: Theme.small; elide: Text.ElideMiddle; horizontalAlignment: Text.AlignHCenter }
        DragHandler { id: dragger; target: null }
        TapHandler { onTapped: LiveVideo.show(cell.modelData.uuid) }
        TapHandler { acceptedButtons: Qt.RightButton; onTapped: { menu.input = cell.modelData; menu.popup() } }
        ToolButtonPP {
            anchors { right: th.right; top: th.top; margins: 3 }
            iconName: "eye"; showLabel: false; implicitWidth: 22; implicitHeight: 20
            active: cell.modelData.running
            enabled: !cell.live
            ToolTip.text: cell.modelData.running ? qsTr("Stop Preview") : qsTr("Preview (turns the camera on)")
            onClicked: LiveVideo.preview(cell.modelData.uuid, !cell.modelData.running)
        }
    }
    Text {
        anchors.centerIn: parent; visible: grid.count === 0
        text: qsTr("No video inputs. Click + to add a camera."); color: Theme.textDisabled; font.pixelSize: Theme.body
    }
    Menu {
        id: menu
        property var input: ({})
        MenuItem { text: LiveVideo.live === menu.input.uuid ? qsTr("Clear Live Video") : qsTr("Show"); onTriggered: LiveVideo.live === menu.input.uuid ? LiveVideo.clear() : LiveVideo.show(menu.input.uuid) }
        MenuItem { text: qsTr("Edit…"); onTriggered: inputDialog.edit(menu.input.uuid) }
        MenuSeparator {}
        MenuItem { text: qsTr("Delete"); onTriggered: LiveVideo.removeInput(menu.input.uuid) }
    }
    LiveVideoInputDialog { id: inputDialog }
}
