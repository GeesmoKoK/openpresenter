import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import OpenPresenter

// Calendar (View ▸ Calendar, SPEC §4.20): enable, events, repeat rules, actions, Test.
ShowControlsWindow {
    id: win
    width: 900; height: 560
    title: qsTr("Calendar")
    property string pick
    property bool upcomingOnly: false
    readonly property var shown: CalendarSchedule.events.filter(e => !upcomingOnly || e.upcoming)
    readonly property string selected: shown.find(e => e.uuid === pick) ? pick : (shown.length ? shown[0].uuid : "")
    readonly property var ev: CalendarSchedule.events.find(e => e.uuid === selected) || null
    readonly property var dayNames: [qsTr("Sun"), qsTr("Mon"), qsTr("Tue"), qsTr("Wed"), qsTr("Thu"), qsTr("Fri"), qsTr("Sat")]
    function fmt(d) { return d && !isNaN(d) ? Qt.formatDateTime(d, "yyyy-MM-dd HH:mm") : "" }
    function parse(s) { const m = s.match(/(\d{4})-(\d{1,2})-(\d{1,2})\s+(\d{1,2}):(\d{2})/); if (!m) return null
        const d = new Date(+m[1], +m[2] - 1, +m[3], +m[4], +m[5])
        return d.getMonth() === m[2] - 1 && d.getDate() === +m[3] && d.getHours() === +m[4] ? d : null }   // 31 February is not 3 March
    function saveInfo() {
        if (!ev) return
        const d = parse(dateField.text)
        CalendarSchedule.setInfo(selected, nameField.text, descField.text, d || ev.date)
        if (!d) dateField.text = fmt(ev.date)   // not a date: the one that counts is shown again
    }
    function saveRepeat() {
        const days = []
        for (let i = 0; i < 7; ++i) if (dayRep.itemAt(i).checked) days.push(i + 1)
        CalendarSchedule.setRepeat(selected, days, hasEnd.checked, parse(endField.text) || (ev.hasEnd ? ev.end : new Date(Math.max(ev.date, new Date()) + 30 * 86400000)))   // at first a month; ending now would end the event
        if (ev && ev.hasEnd) endField.text = fmt(ev.end)
    }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10
        spacing: 8
        RowLayout {
            ShowControlsCheck { objectName: "calendarEnable"; text: qsTr("Enable Calendar"); checked: CalendarSchedule.active; onToggled: CalendarSchedule.active = checked }
            Item { Layout.fillWidth: true }
            Button { implicitHeight: 24; text: qsTr("Add"); onClicked: win.pick = CalendarSchedule.add() }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 10
            ColumnLayout {
                Layout.preferredWidth: 260; Layout.fillHeight: true
                ListView {
                    id: list
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    model: win.shown
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        width: list.width; height: 40
                        color: win.selected === modelData.uuid ? Theme.highlight : index % 2 ? Theme.panel : Theme.panelAlt
                        Column {
                            x: 8; anchors.verticalCenter: parent.verticalCenter
                            Text { textFormat: Text.PlainText; text: modelData.name; color: modelData.upcoming ? Theme.text : Theme.textDisabled; font.pixelSize: Theme.body }
                            Text { text: modelData.upcoming ? qsTr("Next: ") + win.fmt(modelData.next) : qsTr("Past"); color: Theme.textDim; font.pixelSize: Theme.tiny }
                        }
                        MouseArea { anchors.fill: parent; onClicked: { const w = win, id = modelData.uuid; list.forceActiveFocus(); w.pick = id } }   // the field being typed in saves first, which makes these rows anew
                    }
                    Text { anchors.centerIn: parent; visible: list.count === 0; text: qsTr("No events"); color: Theme.textDisabled }
                }
                ShowControlsCheck { text: qsTr("Upcoming only"); font.pixelSize: Theme.small; checked: win.upcomingOnly; onToggled: win.upcomingOnly = checked }
            }
            ColumnLayout {
                Layout.fillWidth: true; Layout.fillHeight: true
                visible: win.ev !== null
                GridLayout {
                    columns: 2; columnSpacing: 8; rowSpacing: 4
                    Text { text: qsTr("Name"); color: Theme.textDim; font.pixelSize: Theme.small }
                    ShowControlsField { id: nameField; objectName: "calendarName"; Layout.fillWidth: true; implicitHeight: 24; owner: win.selected; value: win.ev ? win.ev.name : ""; onEditingFinished: win.saveInfo() }
                    Text { text: qsTr("Description"); color: Theme.textDim; font.pixelSize: Theme.small }
                    ShowControlsField { id: descField; Layout.fillWidth: true; implicitHeight: 24; owner: win.selected; value: win.ev ? win.ev.description : ""; onEditingFinished: win.saveInfo() }
                    Text { text: qsTr("Date & Time"); color: Theme.textDim; font.pixelSize: Theme.small }
                    ShowControlsField { id: dateField; objectName: "calendarDate"; Layout.preferredWidth: 150; implicitHeight: 24; placeholderText: "yyyy-MM-dd HH:mm"; owner: win.selected; value: win.ev ? win.fmt(win.ev.date) : ""; onEditingFinished: win.saveInfo() }
                    Text { text: qsTr("Repeat"); color: Theme.textDim; font.pixelSize: Theme.small }
                    RowLayout {
                        spacing: 0
                        Repeater {
                            id: dayRep
                            model: 7
                            ShowControlsCheck { text: win.dayNames[index]; font.pixelSize: Theme.tiny; checked: win.ev ? win.ev.days.indexOf(index + 1) >= 0 : false; onToggled: win.saveRepeat() }
                        }
                    }
                    Text { text: qsTr("End Repeat"); color: Theme.textDim; font.pixelSize: Theme.small }
                    RowLayout {
                        ShowControlsCheck { id: hasEnd; checked: win.ev ? win.ev.hasEnd : false; onToggled: win.saveRepeat() }
                        ShowControlsField { id: endField; enabled: hasEnd.checked; Layout.preferredWidth: 150; implicitHeight: 24; owner: win.selected; value: win.ev && win.ev.hasEnd ? win.fmt(win.ev.end) : ""; onEditingFinished: win.saveRepeat() }
                        Button { implicitHeight: 24; text: qsTr("Skip Next"); font.pixelSize: Theme.small; enabled: win.ev && win.ev.upcoming; onClicked: CalendarSchedule.excludeDate(win.selected, win.ev.next) }
                    }
                }
                Text { text: qsTr("Actions"); color: Theme.textDim; font.pixelSize: Theme.small }
                ActionListEditor {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    actions: { if (!CalendarSchedule.events) return []; return CalendarSchedule.actions(win.selected) }
                    onEdited: (l) => CalendarSchedule.setActions(win.selected, l)
                }
                RowLayout {
                    Button { implicitHeight: 24; text: qsTr("Test"); onClicked: CalendarSchedule.test(win.selected) }
                    Button { implicitHeight: 24; text: qsTr("Delete"); onClicked: CalendarSchedule.remove(win.selected) }
                    Item { Layout.fillWidth: true }
                    Button { implicitHeight: 24; text: qsTr("Done"); onClicked: win.close() }
                }
            }
        }
    }
}
