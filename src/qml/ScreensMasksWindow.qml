import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Masks (SPEC §4.5): masks are slides whose black shapes block the output; assigned per screen in Looks.
ScreensToolWindow {
    id: win
    width: 820; height: 480
    title: qsTr("Masks")
    property string sel: Screens.masks.length ? Screens.masks[0].uuid : ""
    readonly property var presets: [["frame", qsTr("Frame")], ["letterbox", qsTr("Letterbox")], ["pillarbox", qsTr("Pillarbox")], ["top", qsTr("Top Bar")], ["bottom", qsTr("Bottom Bar")], ["blank", qsTr("Blank")]]
    readonly property var shape: { if (Screens.revision < 0) return undefined; return Screens.maskPreset(sel) }   // {preset, amount}; preset "" = drawn by hand

    Component { id: editor; ScreensMaskEditor {} }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.preferredWidth: 200; Layout.fillHeight: true; color: Theme.panelAlt
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 6
                RowLayout {
                    Text { Layout.fillWidth: true; text: qsTr("Masks"); color: Theme.textDim; font.bold: true; font.pixelSize: Theme.small }
                    ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 24; implicitHeight: 22; onClicked: win.sel = Screens.addMask("") }
                }
                ListView {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    model: { if (Screens.revision < 0) return undefined; return Screens.masks }
                    delegate: Rectangle {
                        width: ListView.view.width; height: 26;
                        color: win.sel === modelData.uuid ? Theme.picked : "transparent"
                        Text { anchors.verticalCenter: parent.verticalCenter; x: 8; textFormat: Text.PlainText; text: modelData.name; color: Theme.text }
                        MouseArea { anchors.fill: parent; onClicked: win.sel = modelData.uuid }
                    }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 12
            enabled: win.sel.length > 0
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: width * 9 / 16; Layout.maximumHeight: 300
                color: "#4A6FA5"
                Text { anchors.centerIn: parent; text: qsTr("Visible area"); color: "white"; font.pixelSize: 20 }
                MaskView { anchors.fill: parent; mask: win.sel }
            }
            ScreensField { label: qsTr("Name"); TextField { Layout.fillWidth: true; implicitHeight: 24; text: (Screens.masks.find(m => m.uuid === win.sel) || {}).name || ""; onEditingFinished: Screens.renameMask(win.sel, text) } }
            ScreensField { label: qsTr("Preset"); ComboBox {
                objectName: "maskPreset"; Layout.fillWidth: true; implicitHeight: 24; model: win.presets.map(p => p[1])
                currentIndex: win.presets.findIndex(p => p[0] === win.shape.preset); displayText: currentIndex < 0 && win.sel ? qsTr("Custom") : currentText
                ToolTip.visible: hovered && win.shape.preset === ""; ToolTip.text: qsTr("Drawn with Edit Shapes. A preset replaces the shapes.")
                onActivated: (i) => Screens.setMaskPreset(win.sel, win.presets[i][0], win.shape.amount)
            } }
            ScreensField { label: qsTr("Size"); Slider { objectName: "maskSize"; Layout.fillWidth: true; from: 0; to: 0.5; enabled: !!win.shape.preset && win.shape.preset !== "blank"; value: win.shape.amount || 0; onMoved: Screens.setMaskPreset(win.sel, win.shape.preset, value) } }
            Item { Layout.fillHeight: true }
            RowLayout {
                Button { objectName: "editMask"; implicitHeight: 26; text: qsTr("Edit Shapes…"); ToolTip.visible: hovered; ToolTip.text: qsTr("Draw any shapes: what they cover is hidden"); onClicked: { const w = editor.createObject(null, { mask: win.sel }); w.show(); w.raise() } }
                Button { implicitHeight: 26; text: qsTr("Delete Mask"); onClicked: { Screens.removeMask(win.sel); win.sel = Screens.masks.length ? Screens.masks[0].uuid : "" } }
                Item { Layout.fillWidth: true }
                Button { implicitHeight: 26; text: qsTr("Done"); onClicked: win.close() }
            }
        }
    }
}
