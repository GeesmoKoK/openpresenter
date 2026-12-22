import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Screens ▸ Test Patterns… (SPEC §4.26): pattern list | preview + properties | target screen + Show.
ScreensToolWindow {
    id: win
    width: 900; height: 520
    title: qsTr("Test Patterns")
    readonly property var tp: Screens.testPattern
    readonly property var patterns: [["videoSync", qsTr("Audio Video Sync")], ["blendGrid", qsTr("Blend Grid")], ["colorBars", qsTr("Color Bars")],
        ["focus", qsTr("Focus")], ["grayScale", qsTr("Greyscale")], ["lines", qsTr("Lines")], ["bounce", qsTr("Bouncing Square")],
        ["radar", qsTr("Radar")], ["black", qsTr("Solid Color: Black")], ["white", qsTr("Solid Color: White")], ["customColor", qsTr("Solid Color: Custom")], ["text", qsTr("Text")]]
    readonly property var screens: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("audience").concat(Screens.screensOfType("stage")) }
    function set(k, v) { const m = Object.assign({}, Screens.testPattern); m[k] = v; Screens.testPattern = m }
    onClosing: Screens.showTestPattern(false)

    RowLayout {
        anchors.fill: parent
        spacing: 0
        ListView {
            Layout.preferredWidth: 220; Layout.fillHeight: true
            model: win.patterns
            delegate: Rectangle {
                width: ListView.view.width; height: 28
                color: win.tp.type === modelData[0] ? Theme.select : "transparent"
                Text { anchors.verticalCenter: parent.verticalCenter; x: 10; text: modelData[1]; color: Theme.text }
                MouseArea { anchors.fill: parent; onClicked: win.set("type", modelData[0]) }
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 12
            ScreensTestPattern { Layout.fillWidth: true; Layout.preferredHeight: width * 9 / 16; Layout.maximumHeight: 300; screenName: qsTr("Preview") }
            GridLayout {
                columns: 2; Layout.fillWidth: true
                visible: win.tp.type === "blendGrid"
                CheckBox { text: qsTr("Grid"); checked: win.tp.drawGrid !== false; onToggled: win.set("drawGrid", checked) }
                CheckBox { text: qsTr("Circles"); checked: win.tp.drawCircles !== false; onToggled: win.set("drawCircles", checked) }
                CheckBox { text: qsTr("Lines"); checked: win.tp.drawLines !== false; onToggled: win.set("drawLines", checked) }
                CheckBox { text: qsTr("Invert Colors"); checked: !!win.tp.invert; onToggled: win.set("invert", checked) }
                ScreensField { label: qsTr("Grid Spacing"); Layout.columnSpan: 2; Slider { Layout.fillWidth: true; from: 20; to: 400; value: win.tp.gridSpacing || 100; onMoved: win.set("gridSpacing", value) } }
            }
            ScreensField { visible: win.tp.type === "white"; label: qsTr("Intensity"); Slider { Layout.fillWidth: true; from: 0; to: 1; value: win.tp.intensity === undefined ? 1 : win.tp.intensity; onMoved: win.set("intensity", value) } }
            ScreensField {
                visible: win.tp.type === "customColor"; label: qsTr("Color")
                Repeater { model: ["#FF0000", "#00FF00", "#0000FF", "#FFFF00", "#00FFFF", "#FF00FF", "#808080"]
                    Rectangle { width: 22; height: 22; color: modelData; border.color: Qt.colorEqual(win.tp.color, modelData) ? "white" : "transparent"; border.width: 2; MouseArea { anchors.fill: parent; onClicked: win.set("color", modelData) } } }
            }
            ScreensField { visible: win.tp.type === "text"; label: qsTr("Text"); TextField { Layout.fillWidth: true; text: win.tp.text || ""; onEditingFinished: win.set("text", text) } }
            Item { Layout.fillHeight: true }
            RowLayout {
                Text { text: qsTr("Screen"); color: Theme.textDim }
                ComboBox {
                    Layout.preferredWidth: 220
                    model: [qsTr("All Screens")].concat(win.screens.map(s => s.name))
                    currentIndex: win.screens.findIndex(s => s.uuid === win.tp.screen) + 1
                    onActivated: (i) => win.set("screen", i > 0 ? win.screens[i - 1].uuid : "")
                }
                Item { Layout.fillWidth: true }
                Button { implicitHeight: 26; objectName: "testPatternShow"; text: win.tp.active ? qsTr("Hide") : qsTr("Show"); highlighted: !!win.tp.active; onClicked: Screens.showTestPattern(!win.tp.active) }
            }
        }
    }
}
