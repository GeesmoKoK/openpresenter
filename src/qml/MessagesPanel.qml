import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Show Controls ▸ Messages (SPEC §4.8): message list; Edit expands the editor (text + tokens,
// theme, dismiss behaviour, transition, Show/Hide).
Item {
    id: root
    property string selected: Messages.list.length ? (Messages.list.find(m => m.uuid === selectedUuid) ? selectedUuid : Messages.list[0].uuid) : ""
    property string selectedUuid
    property bool editing: false
    readonly property var msg: Messages.list.find(m => m.uuid === root.selected) || null
    readonly property bool typing: msgText.activeFocus || title.activeFocus
    function leaveField() { if (typing) root.forceActiveFocus() }   // saves it, for its own message
    // here and not in the row: saving builds the rows again
    function pick(m, left) {
        leaveField()
        selectedUuid = m.uuid
        if (left && m.active) Messages.hide(m.uuid) // click an active message clears it
    }
    function addItem() { leaveField(); selectedUuid = Messages.add(); editing = true; Qt.callLater(() => { title.forceActiveFocus(); title.selectAll() }) }

    component Label2: Text { textFormat: Text.PlainText; color: Theme.textDim; font.pixelSize: Theme.tiny }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: root.editing ? Math.min(contentHeight, 96) : -1
            Layout.fillHeight: !root.editing
            clip: true
            KeepPlace { view: list; items: Messages.list }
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
                    Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: row.modelData.title; color: Theme.text; font.pixelSize: Theme.body; elide: Text.ElideRight }
                    Text { Layout.maximumWidth: 120; textFormat: Text.PlainText; text: row.modelData.text; color: Theme.textDisabled; font.pixelSize: Theme.tiny; elide: Text.ElideRight }
                }
                MouseArea {
                    id: ma
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (e) => {
                        if (e.button === Qt.RightButton && !root.typing) ctx.popup()
                        root.pick(row.modelData, e.button === Qt.LeftButton)
                    }
                    onDoubleClicked: Messages.toggle(row.modelData.uuid)
                }
                ActionDrag { area: ma; action: ({ type: "message", target: row.modelData.uuid, targetName: row.modelData.title }) }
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
                ShowControlsField { id: title; objectName: "messageTitle"; Layout.fillWidth: true; owner: root.selected; value: root.msg ? root.msg.title : ""; onEditingFinished: Messages.rename(root.selected, text) }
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
                    // as in ShowControlsField
                    property var value: root.msg ? root.msg.text : ""
                    property string shown
                    function sync() { if (activeFocus && root.selected === shown) return; shown = root.selected; if (text !== value) text = value }
                    onValueChanged: Qt.callLater(sync)
                    onActiveFocusChanged: Qt.callLater(sync)
                    Component.onCompleted: sync()
                    Connections { target: root; function onSelectedChanged() { Qt.callLater(msgText.sync) } }
                    background: Rectangle { color: Theme.field; border.color: msgText.activeFocus ? Theme.select : "transparent" }
                    onEditingFinished: Messages.setText(root.selected, text)
                    function insertToken(n) { insert(cursorPosition, "{" + n + "}"); Messages.setText(root.selected, text) }
                }
                Label2 { text: qsTr("Preview: ") + ({ v: Timers.tick, p: Messages.preview(root.selected) }).p; Layout.fillWidth: true; elide: Text.ElideRight }
                // token values
                Repeater {
                    model: root.msg ? root.msg.tokens : []
                    ColumnLayout {
                        id: token
                        required property var modelData
                        Layout.fillWidth: true
                        RowLayout {
                            Rectangle {
 implicitHeight: 18; implicitWidth: tk.implicitWidth + 14
                                color: token.modelData.kind === "text" ? Theme.select : token.modelData.kind === "timer" ? Theme.live : Theme.media
                                Text { id: tk; anchors.centerIn: parent; textFormat: Text.PlainText; text: token.modelData.name; color: Theme.selectInk; font.pixelSize: Theme.tiny }
                            }
                            ShowControlsField {
                                Layout.fillWidth: true
                                visible: token.modelData.kind !== "clock"
                                placeholderText: token.modelData.kind === "timer" ? qsTr("Duration override (e.g. 5:00)") : qsTr("Value")
                                text: token.modelData.value
                                onEditingFinished: Messages.setTokenValue(root.selected, token.modelData.name, text)
                            }
                            Label2 { visible: token.modelData.kind === "clock"; text: Timers.clockText }
                        }
                        TimerFormat { visible: token.modelData.kind === "timer"; format: token.modelData.format; onChosen: (unit, style) => Messages.setTokenFormat(root.selected, token.modelData.name, unit, style) }
                    }
                }
                RowLayout {
                    Label2 { text: qsTr("Theme") }
                    ShowControlsCombo {
                        Layout.fillWidth: true; implicitHeight: 22; font.pixelSize: Theme.small
                        objectName: "messageTheme"
                        readonly property var choices: [{ theme: "", slide: 0, name: qsTr("Default (lower third)") }].concat(...Themes.themes.map(t =>
                            t.slides.map((s, i) => ({ theme: t.name, slide: i, name: t.slides.length > 1 ? t.name + " ▸ " + (s || (i + 1)) : t.name }))))
                        model: choices.map(c => c.name)
                        currentIndex: { if (!root.msg || !root.msg.theme) return 0
                            const at = Messages.themeSlideIndex(root.selected); return Math.max(0, choices.findIndex(c => c.theme === root.msg.theme && c.slide === at)) }
                        onActivated: { const c = choices[currentIndex]; Messages.setTheme(root.selected, c.theme, c.slide) }
                    }
                }
                RowLayout {
                    Label2 { text: qsTr("Clear") }
                    ShowControlsCombo {
                        id: clearType
                        Layout.fillWidth: true; implicitHeight: 22; font.pixelSize: Theme.small
                        model: [qsTr("Manually"), qsTr("After Time"), qsTr("After Timers Expire")]
                        currentIndex: root.msg ? root.msg.clearType : 0
                        onActivated: Messages.setClearType(root.selected, currentIndex)
                    }
                    ShowControlsField {
                        visible: clearType.currentIndex === 1
                        Layout.preferredWidth: 44; owner: root.selected; value: root.msg ? root.msg.timeToRemove : "10"
                        validator: DoubleValidator { bottom: 0 }
                        onEditingFinished: Messages.setTimeToRemove(root.selected, Number(text))
                    }
                    Label2 { visible: clearType.currentIndex === 1; text: qsTr("sec") }
                }
                RowLayout {
                    ShowControlsButton { objectName: "messagesTransitionButton"; iconName: "transition"; iconSize: 13; tint: Theme.media; ToolTip.text: qsTr("Messages Transition: ") + Transitions.label(Messages.transition); onClicked: Screens.openWindow("transitions:messages") }
                    Label2 { text: qsTr("Transition") }
                    ShowControlsSpin {
                        value: Math.round(Messages.transitionDuration * 10)
                        onValueModified: Messages.transitionDuration = value / 10
                    }
                    Item { Layout.fillWidth: true }
                    ShowControlsCheck { text: qsTr("Visible on Network"); font.pixelSize: Theme.tiny; checked: root.msg ? root.msg.visibleOnNetwork : true; onToggled: Messages.setVisibleOnNetwork(root.selected, checked) }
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
                    highlighted: true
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
        ShowControlsField { id: tokenName; implicitWidth: 200; placeholderText: qsTr("Token name"); onAccepted: tokenDialog.accept() }
        onOpened: tokenName.forceActiveFocus()
        onAccepted: if (tokenName.text.trim().length) msgText.insertToken(tokenName.text.trim())
    }
}
