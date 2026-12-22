import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// Playlist header, media item or placeholder in the slide view (SPEC §1.4, §4.24).
// A header has its colour, a gear with its settings and, when it has actions, a Trigger button.
Rectangle {
    id: bar
    property var item: ({})
    property int itemIndex: -1
    property bool active: false
    signal picked()
    readonly property bool isHeader: item.kind === "header"
    readonly property bool isMedia: item.kind === "cue"
    readonly property var actions: item.actions || []
    readonly property color ink: isHeader && (color.r * 0.299 + color.g * 0.587 + color.b * 0.114) > 0.6 ? "black" : isHeader ? "white" : Theme.text
    height: isMedia ? 72 : 40
    color: isHeader ? item.color : Theme.panelAlt
    border.width: active ? 2 : 0; border.color: Theme.select

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (m) => { bar.picked(); if (bar.isMedia && !bar.item.missing && m.button === Qt.LeftButton) App.triggerItem(bar.itemIndex) }   // like a slide: a click plays it
        onDoubleClicked: if (bar.isHeader) settings.open()
    }
    RowLayout {
        anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 8
        spacing: 8
        Image {
            visible: bar.isMedia && status === Image.Ready
            Layout.preferredWidth: 100; Layout.preferredHeight: 56
            fillMode: Image.PreserveAspectFit; asynchronous: true
            source: { if (MediaThumbs.revision < 0) return ""; return bar.isMedia && bar.item.file ? MediaThumbs.thumb(bar.item.file) : "" }
        }
        Icon { visible: !bar.isHeader; name: bar.item.missing ? "warning" : bar.isMedia ? "media" : "placeholder"; size: 16; color: bar.item.missing ? Theme.warn : Theme.textDim }
        Text {
            objectName: "itemBarName"
            Layout.fillWidth: true
            text: bar.item.name || ""
            textFormat: Text.PlainText; elide: Text.ElideRight
            color: bar.ink; font.family: Theme.font; font.pixelSize: 14; font.bold: bar.isHeader; font.italic: bar.item.kind === "placeholder"
        }
        Button {
            objectName: "headerTrigger"
            visible: bar.isHeader && bar.actions.length > 0
            text: qsTr("Trigger"); implicitHeight: 26; font.pixelSize: Theme.small
            onClicked: App.triggerItem(bar.itemIndex)
        }
        ToolButtonPP { objectName: "headerGear"; visible: bar.isHeader; iconName: "gear"; showLabel: false; implicitWidth: 30; tint: bar.ink; ToolTip.text: qsTr("Header Settings"); onClicked: { bar.picked(); settings.open() } }
    }

    Popup {
        id: settings
        objectName: "headerSettings"
        x: bar.width - width - 8; y: bar.height
        width: 330; padding: 12; focus: true
        background: Rectangle { color: Theme.panel; radius: 6; border.color: Theme.separator }
        onAboutToHide: nameField.commit()
        readonly property int at: bar.actions.findIndex(a => a.type === "timer")   // the one these controls change
        readonly property var act: at < 0 ? null : bar.actions[at]
        function set(changes) { App.setHeaderTimer(bar.itemIndex, Object.assign({}, act || Actions.newAction("timer"), changes)) }

        component Lbl: Text { textFormat: Text.PlainText; color: Theme.textDim; font.pixelSize: Theme.small }
        contentItem: GridLayout {
            columns: 2; columnSpacing: 10; rowSpacing: 8
            Lbl { text: qsTr("Name") }
            ShowControlsField {
                id: nameField
                objectName: "headerName"
                Layout.fillWidth: true
                text: bar.item.name || ""
                function commit() { if (text.trim() && text !== bar.item.name) App.renamePlaylistItem(bar.itemIndex, text) }
                onEditingFinished: commit()
            }
            Lbl { text: qsTr("Color") }
            Rectangle {
                objectName: "headerColor"
                Layout.preferredWidth: 60; Layout.preferredHeight: 22; radius: 3
                color: bar.isHeader ? bar.item.color : "transparent"; border.color: Theme.controlHover
                MouseArea { anchors.fill: parent; onClicked: { colors.selectedColor = parent.color; colors.open() } }
            }
            Lbl { text: qsTr("Timer") }
            ShowControlsCombo {
                objectName: "headerTimer"
                Layout.fillWidth: true
                readonly property var items: Timers.list
                model: [qsTr("None")].concat(items.map(t => t.name))
                currentIndex: settings.act ? 1 + items.findIndex(t => t.uuid === settings.act.target || (!settings.act.target && t.name === settings.act.targetName)) : 0
                displayText: settings.act && currentIndex === 0 ? settings.act.targetName || qsTr("Missing timer") : currentText
                onActivated: (i) => i > 0 ? settings.set({ target: items[i - 1].uuid, targetName: items[i - 1].name }) : App.setHeaderTimer(bar.itemIndex, {})
            }
            Lbl { text: qsTr("Action"); visible: !!settings.act }
            ShowControlsCombo {
                objectName: "headerTimerOp"
                visible: !!settings.act
                Layout.fillWidth: true
                model: [qsTr("Start"), qsTr("Stop"), qsTr("Reset"), qsTr("Reset and Start"), qsTr("Stop and Reset"), qsTr("Increment")]
                currentIndex: settings.act ? settings.act.op || 0 : 0
                onActivated: (i) => settings.set({ op: i })
            }
            Lbl { text: qsTr("Increment (s)"); visible: !!settings.act && settings.act.op === 5 }
            ShowControlsField { visible: !!settings.act && settings.act.op === 5; Layout.preferredWidth: 80; text: settings.act ? settings.act.increment || 0 : 0; onEditingFinished: settings.set({ increment: Number(text) || 0 }) }
            Lbl { text: qsTr("Set Configuration"); visible: !!settings.act }
            RowLayout {
                visible: !!settings.act
                ShowControlsCheck { objectName: "headerSetConfig"; checked: !!(settings.act && settings.act.setConfig); onToggled: settings.set({ setConfig: checked }) }
                ShowControlsField { objectName: "headerDuration"; enabled: !!(settings.act && settings.act.setConfig); Layout.preferredWidth: 80; text: settings.act && settings.act.duration || "00:05:00"; onEditingFinished: if (settings.act && text !== settings.act.duration) settings.set({ duration: text }) }
            }
            // actions that came with the file and have no control here: kept, and run by Trigger
            Lbl { readonly property var others: bar.actions.filter((a, i) => i !== settings.at); visible: others.length > 0; Layout.columnSpan: 2; Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
                  text: qsTr("Also runs: %1").arg(others.map(a => Actions.describe(a)).join(", ")) }
        }
    }
    ColorDialog { id: colors; onAccepted: App.setHeaderColor(bar.itemIndex, selectedColor) }
}
