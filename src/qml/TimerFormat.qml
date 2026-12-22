import QtQuick
import QtQuick.Layouts
import OpenPresenter

// How a timer or countdown is drawn: hours, minutes, seconds, milliseconds, and a sample.
ColumnLayout {
    id: root
    property var format: ({})   // timermath::formatMap
    signal chosen(string unit, int style)
    Layout.fillWidth: true
    spacing: 4
    Repeater {
        model: [{ unit: "hour", name: qsTr("Hours") }, { unit: "minute", name: qsTr("Minutes") }, { unit: "second", name: qsTr("Seconds") }, { unit: "millisecond", name: qsTr("Milliseconds") }]
        RowLayout {
            id: row
            required property var modelData
            Text { textFormat: Text.PlainText; text: row.modelData.name; color: Theme.textDim; font.pixelSize: Theme.small; Layout.preferredWidth: 78; elide: Text.ElideRight }
            ComboBox {
                id: box
                objectName: "timerFormat_" + row.modelData.unit
                Layout.fillWidth: true
                // in the order of Timer.Format.Style
                model: row.modelData.unit === "millisecond" ? [qsTr("Hidden"), qsTr("5"), qsTr("50"), qsTr("5, only when not 0"), qsTr("50, only when not 0")]
                                                            : [qsTr("Hidden"), qsTr("5"), qsTr("05"), qsTr("5, only when not 0"), qsTr("05, only when not 0")]
                readonly property int bound: (root.format || {})[row.modelData.unit] || 0
                currentIndex: bound
                // bound again first: the choice may replace this row, and is refused when it hides the last unit
                onActivated: (i) => { currentIndex = Qt.binding(() => box.bound); root.chosen(row.modelData.unit, i) }
            }
        }
    }
    Text { objectName: "timerFormatSample"; Layout.leftMargin: 84; textFormat: Text.PlainText; text: (root.format || {}).sample || ""; color: Theme.text; font.pixelSize: Theme.small }
}
