import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Show Controls ▸ Timers (SPEC §4.9): clock row + one row per timer.
Item {
    id: root
    function addItem() {   // its name comes first
        Timers.add()
        Qt.callLater(() => {
            list.positionViewAtEnd()
            const r = list.itemAtIndex(list.count - 1)
            if (r) { r.nameField.forceActiveFocus(); r.nameField.selectAll() }
        })
    }
    property var collapsed: ({})   // by uuid: delegates are rebuilt whenever the list changes
    readonly property var typeNames: ({ countdown: qsTr("Countdown"), countdownToTime: qsTr("Countdown to Time"), elapsed: qsTr("Elapsed Time") })


    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        // system clock
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 30; color: Theme.panelAlt
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                Icon { name: "timers"; size: 14; color: Theme.textDim }
                Text { text: qsTr("Clock"); color: Theme.textDim; font.pixelSize: Theme.small }
                ShowControlsField { Layout.preferredWidth: 90; text: Timers.clockFormat; onEditingFinished: Timers.clockFormat = text; ToolTip.visible: hovered; ToolTip.text: qsTr("Clock format (e.g. h:mm AP, HH:mm:ss, ddd d MMM h:mm AP)") }
                Item { Layout.fillWidth: true }
                Text { objectName: "clockText"; textFormat: Text.PlainText; text: Timers.clockText; color: Theme.text; font.pixelSize: Theme.body; font.family: Theme.font; font.features: Theme.digits }
            }
        }
        ListView {
            id: list
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            // A new list builds the rows again: not under a field that is being typed in, unless a timer came or went.
            readonly property bool typing: {
                let i = list.Window.activeFocusItem
                if (!i || i.cursorPosition === undefined) return false
                while (i && i !== list) i = i.parent
                return i === list
            }
            function refresh() { if (!typing || Timers.list.length !== count) keep.show(Timers.list) }
            KeepPlace { id: keep; view: list }
            onTypingChanged: Qt.callLater(refresh)   // the field that is left saves first
            Connections { target: Timers; function onTimersChanged() { list.refresh() } }
            Component.onCompleted: refresh()
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                property alias nameField: timerName
                required property var modelData
                required property int index
                readonly property bool expanded: !root.collapsed[modelData.uuid]
                readonly property bool running: { if (Timers.tick < 0) return false; return Timers.isRunning(modelData.uuid) }
                readonly property bool expired: { if (Timers.tick < 0) return false; return Timers.isExpired(modelData.uuid) }
                width: list.width
                height: col.implicitHeight + 8
                color: index % 2 ? Theme.panel : Theme.panelAlt
                ColumnLayout {
                    id: col
                    x: 6; y: 4; width: parent.width - 12
                    spacing: 4
                    RowLayout {
                        spacing: 4
                        ShowControlsButton { iconName: "chevron"; implicitWidth: 18; implicitHeight: 20; rotation: row.expanded ? 0 : -90; onClicked: { const c = Object.assign({}, root.collapsed); c[row.modelData.uuid] = row.expanded; root.collapsed = c } }
                        ShowControlsButton {
                            visible: row.expanded
                            iconName: "timers"; implicitWidth: 24; implicitHeight: 20
                            ToolTip.text: root.typeNames[row.modelData.type]
                            onClicked: typeMenu.popup()
                            Menu {
                                id: typeMenu
                                Repeater {
                                    model: ["countdown", "countdownToTime", "elapsed"]
                                    MenuItem { text: root.typeNames[modelData]; checkable: true; checked: row.modelData.type === modelData; onTriggered: Timers.setType(row.modelData.uuid, modelData) }
                                }
                            }
                        }
                        ShowControlsField { id: timerName; objectName: "timerName"; Layout.fillWidth: true; Layout.minimumWidth: 40; Layout.preferredWidth: 80; text: row.modelData.name; onEditingFinished: Timers.rename(row.modelData.uuid, text) }
                        ShowControlsButton { iconName: "back15"; implicitWidth: 22; implicitHeight: 20; ToolTip.text: qsTr("Reset"); onClicked: Timers.reset(row.modelData.uuid) }
                        Text {
                            objectName: "timerReadout"
                            textFormat: Text.PlainText; text: { if (Timers.tick < 0) return ""; return Timers.text(row.modelData.uuid) }
                            color: row.expired ? Theme.err : row.running ? Theme.text : Theme.textDim
                            font.pixelSize: Theme.body; font.family: Theme.font; font.features: Theme.digits
                        }
                        Button {
                            implicitHeight: 22; implicitWidth: 48
                            font.pixelSize: Theme.small
                            text: row.running ? qsTr("Stop") : qsTr("Start")
                            onClicked: Timers.toggle(row.modelData.uuid)
                            background: Rectangle { color: row.running ? Theme.select : Theme.control; opacity: parent.down ? 0.7 : 1 }
                            contentItem: Text { textFormat: Text.PlainText; text: parent.text; color: row.running ? Theme.selectInk : Theme.text; font: parent.font; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }
                    }
                    // configuration
                    RowLayout {
                        visible: row.expanded
                        Layout.leftMargin: 26
                        spacing: 4
                        Text { text: root.typeNames[row.modelData.type]; color: Theme.textDim; font.pixelSize: Theme.tiny }
                        ShowControlsField {
                            visible: row.modelData.type === "countdown"
                            Layout.preferredWidth: 70; text: row.modelData.duration
                            onEditingFinished: Timers.setDuration(row.modelData.uuid, text)
                        }
                        ShowControlsField {
                            id: tod
                            visible: row.modelData.type === "countdownToTime"
                            Layout.preferredWidth: 52; text: row.modelData.timeOfDay
                            onEditingFinished: Timers.setTimeOfDay(row.modelData.uuid, text, period.currentIndex)
                        }
                        ShowControlsCombo {
                            id: period
                            visible: row.modelData.type === "countdownToTime"
                            implicitHeight: 22; implicitWidth: 54; font.pixelSize: Theme.small
                            model: [qsTr("AM"), qsTr("PM"), qsTr("24h")]
                            currentIndex: row.modelData.period
                            onActivated: Timers.setTimeOfDay(row.modelData.uuid, tod.text, currentIndex)
                        }
                        ShowControlsField { id: st; visible: row.modelData.type === "elapsed"; Layout.preferredWidth: 66; text: row.modelData.startTime; onEditingFinished: Timers.setElapsed(row.modelData.uuid, text, en.text, hasEnd.checked) }
                        ShowControlsCheck { id: hasEnd; visible: row.modelData.type === "elapsed"; text: qsTr("End"); font.pixelSize: Theme.tiny; checked: row.modelData.hasEndTime; onToggled: Timers.setElapsed(row.modelData.uuid, st.text, en.text, checked) }
                        ShowControlsField { id: en; visible: row.modelData.type === "elapsed" && hasEnd.checked; Layout.preferredWidth: 66; text: row.modelData.endTime; onEditingFinished: Timers.setElapsed(row.modelData.uuid, st.text, text, true) }
                        Item { Layout.fillWidth: true }
                        ShowControlsCheck { text: qsTr("Overrun"); font.pixelSize: Theme.tiny; checked: row.modelData.overrun; onToggled: Timers.setOverrun(row.modelData.uuid, checked) }
                    }
                }
                MouseArea {
                    id: ma
                    anchors.fill: parent; z: -1
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (e) => { if (e.button === Qt.RightButton) ctx.popup() }
                }
                ActionDrag { area: ma; action: ({ type: "timer", target: row.modelData.uuid, targetName: row.modelData.name }) }
                Menu {
                    id: ctx
                    MenuItem { text: qsTr("Start"); onTriggered: Timers.start(row.modelData.uuid) }
                    MenuItem { text: qsTr("Stop"); onTriggered: Timers.stop(row.modelData.uuid) }
                    MenuItem { text: qsTr("Reset"); onTriggered: Timers.reset(row.modelData.uuid) }
                    MenuItem { text: qsTr("Increment 1 Minute"); onTriggered: Timers.increment(row.modelData.uuid, 60) }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Move Up"); enabled: row.index > 0; onTriggered: Timers.move(row.index, row.index - 1) }
                    MenuItem { text: qsTr("Move Down"); enabled: row.index < list.count - 1; onTriggered: Timers.move(row.index, row.index + 1) }
                    MenuItem { text: qsTr("Delete"); onTriggered: Timers.remove(row.modelData.uuid) }
                }
            }
            Text { anchors.centerIn: parent; visible: list.count === 0; text: qsTr("No timers — click + to add one"); color: Theme.textDisabled; font.pixelSize: Theme.small }
        }
    }
}
