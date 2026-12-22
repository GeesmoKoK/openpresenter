import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// Toolbar Text (SPEC §1.2 #2): quick format of the selected slide, or of every slide of the selected
// presentation when none is selected. Only the options touched are applied, in one undo step.
Popup {
    id: pop
    objectName: "textPopover"
    property int cue: -1
    property var cues: cue >= 0 ? [cue] : []    // the selected slides
    property var start: ({})    // style of the first text element, to fill the controls
    property var style: ({})    // what the user changed
    width: 340
    padding: 10
    background: Rectangle { color: Theme.panel; radius: 6; border.color: Theme.separator }
    onAboutToShow: { start = App.selectedPath ? EditorOps.slideTextStyle(App.selectedPath, cue) : {}; style = {} }

    function val(k, def) { return style[k] !== undefined ? style[k] : start[k] !== undefined ? start[k] : def }
    function set(k, v) { const s = Object.assign({}, style); s[k] = v; style = s }
    function apply() {
        if (!App.selectedPath || Object.keys(style).length === 0) return 0
        const n = EditorOps.formatSlides(App.selectedPath, cues, style)
        style = {}
        return n
    }

    component Lbl: Text { textFormat: Text.PlainText; color: Theme.textDim; font.pixelSize: Theme.small; Layout.preferredWidth: 58 }
    component Toggle: Button {
        id: tg
        property string key
        checkable: true
        checked: !!pop.val(key, false)
        onToggled: pop.set(key, checked)
        implicitWidth: 30; implicitHeight: 24
        font.pixelSize: Theme.body
        background: Rectangle { radius: 4; color: tg.checked ? Theme.select : tg.hovered ? Theme.controlHover : Theme.control }
    }
    component Swatch: Rectangle {
        id: sw
        property string key
        property color def: "white"
        implicitWidth: 40; implicitHeight: 20
        radius: 3; border.color: Theme.controlHover
        color: pop.val(key, def)
        MouseArea { anchors.fill: parent; onClicked: dlg.open() }
        ColorDialog { id: dlg; selectedColor: sw.color; options: ColorDialog.ShowAlphaChannel; onAccepted: pop.set(sw.key, selectedColor) }
    }
    component Spin: SpinBox {
        property string key
        property real def: 0
        editable: true; wheelEnabled: true; from: 0; to: 400
        implicitWidth: 72; implicitHeight: 22
        padding: 0; leftPadding: 18; rightPadding: 18
        font.pixelSize: Theme.small
        palette.text: Theme.text; palette.base: Theme.control
        value: Math.round(pop.val(key, def))
        onValueModified: pop.set(key, value)
        background: Rectangle { radius: 3; color: Theme.control }
        down.indicator: Item { width: 18; height: parent.height; Icon { anchors.centerIn: parent; name: "minus"; size: 10; color: Theme.textDim } }
        up.indicator: Item { x: parent.width - width; width: 18; height: parent.height; Icon { anchors.centerIn: parent; name: "plus"; size: 10; color: Theme.textDim } }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 6
        Text {
            text: pop.cues.length > 1 ? qsTr("Text — %1 selected slides").arg(pop.cues.length) : pop.cues.length ? qsTr("Text — selected slide") : qsTr("Text — all slides of the presentation")
            color: Theme.text; font.pixelSize: Theme.body; font.weight: Font.DemiBold
        }
        RowLayout {
            Layout.fillWidth: true
            Lbl { text: qsTr("Font") }
            ComboBox {
                id: fam
                objectName: "textFont"
                Layout.fillWidth: true
                model: Qt.fontFamilies()
                currentIndex: model.indexOf(pop.val("font.family", ""))
                onActivated: (i) => pop.set("font.family", model[i])
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Lbl { text: qsTr("Size") }
            Spin { objectName: "textSize"; key: "font.size"; def: 72; from: 1; to: 2000 }
            Item { Layout.fillWidth: true }
            Swatch { objectName: "textColor"; key: "color" }
        }
        RowLayout {
            Layout.fillWidth: true
            Lbl { text: qsTr("Style") }
            Toggle { key: "bold"; text: "B"; font.bold: true }
            Toggle { key: "italic"; text: "I"; font.italic: true }
            Toggle { key: "underline"; text: "U"; font.underline: true }
        }
        RowLayout {
            Layout.fillWidth: true
            Lbl { text: qsTr("Alignment") }
            Repeater {
                model: ["alignLeft", "alignHCenter", "alignRight", "distH"]
                Button {
                    id: al
                    required property int index
                    required property string modelData
                    implicitWidth: 30; implicitHeight: 24
                    ToolTip.text: [qsTr("Left"), qsTr("Center"), qsTr("Right"), qsTr("Justify")][index]; ToolTip.visible: hovered
                    background: Rectangle { radius: 4; color: pop.val("align", -1) === al.index ? Theme.select : al.hovered ? Theme.controlHover : Theme.control }
                    contentItem: Item { Icon { anchors.centerIn: parent; name: al.modelData; size: 15 } }
                    onClicked: pop.set("align", index)
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Lbl { text: qsTr("Stroke") }
            CheckBox { objectName: "textStroke"; checked: !!pop.val("tstroke.enable", false); onToggled: pop.set("tstroke.enable", checked) }
            Spin { key: "tstroke.width"; def: 1; to: 50 }
            Item { Layout.fillWidth: true }
            Swatch { key: "tstroke.color"; def: "black" }
        }
        RowLayout {
            Layout.fillWidth: true
            Lbl { text: qsTr("Shadow") }
            CheckBox { objectName: "textShadow"; checked: !!pop.val("tshadow.enable", false); onToggled: pop.set("tshadow.enable", checked) }
            Spin { key: "tshadow.radius"; def: 5; to: 100; ToolTip.text: qsTr("Blur"); ToolTip.visible: hovered }
            Spin { key: "tshadow.offset"; def: 5; to: 100; ToolTip.text: qsTr("Offset"); ToolTip.visible: hovered }
            Swatch { key: "tshadow.color"; def: "black" }
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Cancel"); onClicked: pop.close() }
            Button { objectName: "textApply"; text: qsTr("Apply"); highlighted: true; enabled: Object.keys(pop.style).length > 0 && !!App.selectedPath; onClicked: { pop.apply(); pop.close() } }
        }
    }
}
