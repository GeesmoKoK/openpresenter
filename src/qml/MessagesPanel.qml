import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Ambon

// Show Controls ▸ Messages (SPEC §4.8): message list; Edit expands the editor (text + tokens,
// theme, dismiss behaviour, transition, Show/Hide).
Item {
    id: root
    property string selected: Messages.list.length ? (Messages.list.find(m => m.uuid === selectedUuid) ? selectedUuid : Messages.list[0].uuid) : ""
    property string selectedUuid
    property bool editing: false
    readonly property var msg: Messages.list.find(m => m.uuid === root.selected) || null
    function addItem() { selectedUuid = Messages.add(); editing = true }

    component Field: TextField {
        implicitHeight: 22
        font.pixelSize: Theme.small
        selectByMouse: true
        leftPadding: 4; rightPadding: 4; topPadding: 2; bottomPadding: 2
        color: Theme.text
        background: Rectangle { radius: 3; color: Theme.control; border.color: parent.activeFocus ? Theme.select : "transparent" }
    }
    component Label2: Text { color: Theme.textDim; font.pixelSize: Theme.tiny }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: root.editing ? Math.min(contentHeight, 96) : -1
            Layout.fillHeight: !root.editing
            clip: true
            model: Messages.list
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                width: list.width; height: Theme.rowHeight + 4
                color: root.selected === modelData.uuid ? Theme.highlight : index % 2 ? Theme.panel : Theme.panelAlt
                Rectangle { width: 3; height: parent.height; color: Theme.live; visible: row.modelData.active }
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                    Icon { name: "messages"; size: 13; color: row.modelData.active ? Theme.live : Theme.textDim }
                    Text { Layout.fillWidth: true; text: row.modelData.title; color: Theme.text; font.pixelSize: Theme.body; elide: Text.ElideRight }
                    Text { Layout.maximumWidth: 120; text: row.modelData.text; color: Theme.textDisabled; font.pixelSize: Theme.tiny; elide: Text.ElideRight }
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (e) => {
                        root.selectedUuid = row.modelData.uuid
                        if (e.button === Qt.RightButton) ctx.popup()
                        else if (row.modelData.active) Messages.hide(row.modelData.uuid) // click an active message clears it
                    }
                    onDoubleClicked: Messages.toggle(row.modelData.uuid)
                }
                Menu {
                    id: ctx
                    MenuItem { text: row.modelData.active ? qsTr("Hide") : qsTr("Show"); onTriggered: Messages.toggle(row.modelData.uuid) }
                    MenuItem { text: qsTr("Edit…"); onTriggered: root.editing = true }
                    MenuItem { text: qsTr("Delete"); onTriggered: Messages.remove(row.modelData.uuid) }
                }
            }
            Keys.onDeletePressed: if (root.selected) Messages.remove(root.selected)
            Text { anchors.centerIn: parent; visible: list.count === 0; text: qsTr("No messages — click + to add one"); color: Theme.textDisabled; font.pixelSize: Theme.small }
        }

        // editor
        ScrollView {
            id: editor
            Layout.fillWidth: true; Layout.fillHeight: true
            visible: root.editing && root.msg !== null
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                width: editor.availableWidth - 16
                x: 8
                spacing: 4
                Item { implicitHeight: 2 }
                Label2 { text: qsTr("Name") }
                Field { objectName: "messageTitle"; Layout.fillWidth: true; text: root.msg ? root.msg.title : ""; onEditingFinished: Messages.rename(root.selected, text) }
                RowLayout {
                    Label2 { text: qsTr("Message"); Layout.fillWidth: true }
                    Button {
                        implicitHeight: 20; font.pixelSize: Theme.tiny
                        text: qsTr("Add a Token ▾")
                        onClicked: tokenMenu.popup()
                        Menu {
                            id: tokenMenu
                            MenuItem { text: qsTr("Text Token…"); onTriggered: { tokenName.text = ""; tokenDialog.open() } }
                            Menu {
                                title: qsTr("Timer")
                                Repeater {
                                    model: Timers.list
                                    MenuItem { text: modelData.name; onTriggered: msgText.insertToken(modelData.name) }
                                }
                            }
                            MenuItem { text: qsTr("Clock"); onTriggered: msgText.insertToken("Clock") }
                        }
                    }
                }
                TextArea {
                    id: msgText
                    objectName: "messageText"
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(48, implicitHeight)
                    wrapMode: TextArea.Wrap
                    font.pixelSize: Theme.small
                    color: Theme.text
                    selectByMouse: true
                    text: root.msg ? root.msg.text : ""
                    background: Rectangle { radius: 3; color: Theme.control; border.color: msgText.activeFocus ? Theme.select : "transparent" }
                    onEditingFinished: Messages.setText(root.selected, text)
                    function insertToken(n) { insert(cursorPosition, "{" + n + "}"); Messages.setText(root.selected, text) }
                }
                Label2 { text: qsTr("Preview: ") + ({ v: Timers.tick, p: Messages.preview(root.selected) }).p; Layout.fillWidth: true; elide: Text.ElideRight }
                // token values
                Repeater {
                    model: root.msg ? root.msg.tokens : []
                    RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        Rectangle {
                            radius: 8; implicitHeight: 18; implicitWidth: tk.implicitWidth + 14
                            color: modelData.kind === "text" ? Theme.select : modelData.kind === "timer" ? Theme.live : Theme.media
                            Text { id: tk; anchors.centerIn: parent; text: modelData.name; color: "white"; font.pixelSize: Theme.tiny }
                        }
                        Field {
                            Layout.fillWidth: true
                            visible: modelData.kind !== "clock"
                            placeholderText: modelData.kind === "timer" ? qsTr("Duration override (e.g. 5:00)") : qsTr("Value")
                            text: modelData.value
                            onEditingFinished: Messages.setTokenValue(root.selected, modelData.name, text)
                        }
                        Label2 { visible: modelData.kind === "clock"; text: Timers.clockText }
                    }
                }
                RowLayout {
                    Label2 { text: qsTr("Theme") }
                    ComboBox {
                        Layout.fillWidth: true; implicitHeight: 22; font.pixelSize: Theme.small
                        model: [qsTr("Default (lower third)")].concat(Messages.themes)
                        currentIndex: root.msg && root.msg.theme ? Math.max(0, Messages.themes.indexOf(root.msg.theme) + 1) : 0
                        onActivated: Messages.setTheme(root.selected, currentIndex > 0 ? Messages.themes[currentIndex - 1] : "", 0)
                    }
                }
                RowLayout {
                    Label2 { text: qsTr("Clear") }
                    ComboBox {
                        id: clearType
                        Layout.fillWidth: true; implicitHeight: 22; font.pixelSize: Theme.small
                        model: [qsTr("Manually"), qsTr("After Time"), qsTr("After Timers Expire")]
                        currentIndex: root.msg ? root.msg.clearType : 0
                        onActivated: Messages.setClearType(root.selected, currentIndex)
                    }
                    Field {
                        visible: clearType.currentIndex === 1
                        Layout.preferredWidth: 44; text: root.msg ? root.msg.timeToRemove : "10"
                        validator: DoubleValidator { bottom: 0 }
                        onEditingFinished: Messages.setTimeToRemove(root.selected, Number(text))
                    }
                    Label2 { visible: clearType.currentIndex === 1; text: qsTr("sec") }
                }
                RowLayout {
                    Icon { name: "transition"; size: 13; color: Theme.media }
                    Label2 { text: qsTr("Transition") }
                    SpinBox {
                        implicitHeight: 22; implicitWidth: 90; font.pixelSize: Theme.small
                        from: 0; to: 50; editable: true
                        value: Math.round(Messages.transitionDuration * 10)
                        textFromValue: (v) => (v / 10).toFixed(1) + "s"
                        valueFromText: (t) => Math.round(parseFloat(t) * 10)
                        onValueModified: Messages.transitionDuration = value / 10
                    }
                    Item { Layout.fillWidth: true }
                    CheckBox { text: qsTr("Visible on Network"); font.pixelSize: Theme.tiny; checked: root.msg ? root.msg.visibleOnNetwork : true; onToggled: Messages.setVisibleOnNetwork(root.selected, checked) }
                }
                Item { implicitHeight: 4 }
            }
        }

        // footer: Edit · Show / Hide
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 32; color: Theme.toolbar
            RowLayout {
                anchors.fill: parent; anchors.margins: 4
                Button { objectName: "messageEdit"; implicitHeight: 24; font.pixelSize: Theme.small; text: root.editing ? qsTr("Done") : qsTr("Edit"); enabled: root.msg !== null; onClicked: root.editing = !root.editing }
                Item { Layout.fillWidth: true }
                Button {
                    implicitHeight: 24; font.pixelSize: Theme.small; text: qsTr("Hide")
                    enabled: root.msg !== null && root.msg.active
                    onClicked: { msgText.focus = false; Messages.hide(root.selected) }
                }
                Button {
                    objectName: "messageShow"
                    implicitHeight: 24; font.pixelSize: Theme.small; text: qsTr("Show")
                    enabled: root.msg !== null
                    onClicked: { if (msgText.activeFocus) Messages.setText(root.selected, msgText.text); Messages.show(root.selected) }
                    background: Rectangle { radius: 3; color: parent.enabled ? Theme.select : Theme.control; opacity: parent.down ? 0.7 : 1 }
                }
            }
        }
    }

    Dialog {
        id: tokenDialog
        title: qsTr("New Text Token")
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        Field { id: tokenName; width: 200; placeholderText: qsTr("Token name") }
        onAccepted: if (tokenName.text.trim().length) msgText.insertToken(tokenName.text.trim())
    }
}
