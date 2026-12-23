import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Add / edit a video input: name and device. Kinds of input this build cannot open are listed disabled, with the reason.
Dialog {
    id: dlg
    property string uuid
    property var devices: []
    property string device
    property string deviceName
    title: uuid ? qsTr("Edit Video Input") : qsTr("Add Video Input")
    anchors.centerIn: Overlay.overlay
    modal: true
    width: 420
    standardButtons: Dialog.Ok | Dialog.Cancel

    function edit(id) {
        uuid = id
        const cur = LiveVideo.inputs.find(i => i.uuid === id)
        devices = LiveVideo.devices()
        const first = devices.find(d => d.enabled) || ({ id: "", name: "" })
        device = cur ? cur.device : first.id
        deviceName = cur ? cur.deviceName : first.name
        nameField.text = cur ? cur.name : ""
        open()
    }
    onOpened: standardButton(Dialog.Ok).enabled = Qt.binding(() => dlg.device.length > 0)
    onAccepted: {
        if (!uuid) { LiveVideo.addInput(nameField.text, device, deviceName); return }
        LiveVideo.setInput(uuid, "name", nameField.text)
        const cur = LiveVideo.inputs.find(i => i.uuid === uuid)
        if (cur && cur.device !== device) { LiveVideo.setInput(uuid, "device", device); LiveVideo.setInput(uuid, "deviceName", deviceName) }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 6
        TextField { id: nameField; Layout.fillWidth: true; placeholderText: dlg.deviceName || qsTr("Name"); color: Theme.text; selectByMouse: true }
        Text { text: qsTr("Device"); color: Theme.textDim; font.pixelSize: Theme.tiny; font.bold: true; Layout.topMargin: 6 }
        Repeater {
            model: dlg.devices
            ColumnLayout {
                required property var modelData
                spacing: 0
                RadioButton {
                    text: Theme.plain(modelData.name)
                    enabled: modelData.enabled
                    checked: modelData.enabled && dlg.device === modelData.id
                    onClicked: { dlg.device = modelData.id; dlg.deviceName = modelData.name }
                }
                Text { visible: !modelData.enabled; Layout.leftMargin: 34; textFormat: Text.PlainText; text: modelData.reason || ""; color: Theme.textDisabled; font.pixelSize: Theme.tiny }
            }
        }
    }
}
