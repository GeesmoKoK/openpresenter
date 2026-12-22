import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import OpenPresenter

// Macro editor: name, colour, icon, Trigger on Startup and the action list.
ShowControlsWindow {
    id: win
    property string macroUuid
    readonly property var macro: Macros.allMacros.find(m => m.uuid === macroUuid) || null
    width: 760; height: 460
    title: qsTr("Edit Macro") + (macro ? " — " + macro.name : "")
    onClosing: win.destroy()

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10
        spacing: 8
        RowLayout {
            spacing: 8
            Rectangle { implicitWidth: 44; implicitHeight: 44; radius: 6; color: win.macro ? win.macro.color : Theme.control
                MacrosGlyph { anchors.centerIn: parent; size: 24; color: "white"; kind: win.macro ? Macros.iconNames[win.macro.imageType] : "" } }
            ShowControlsField { Layout.fillWidth: true; implicitHeight: 26; text: win.macro ? win.macro.name : ""; onEditingFinished: Macros.rename(win.macroUuid, text) }
            ShowControlsCombo {
                implicitHeight: 26; implicitWidth: 140; font.pixelSize: Theme.small
                model: Macros.iconNames
                currentIndex: win.macro ? win.macro.imageType : 0
                onActivated: Macros.setIcon(win.macroUuid, currentIndex)
            }
            Repeater {
                model: ["#E5484D", "#F5A623", "#FFCC00", "#34C759", "#30B0C7", "#3D8EF7", "#5856D6", "#9B6BDF", "#FF2D55", "#8E8E93"]
                Rectangle {
                    implicitWidth: 18; implicitHeight: 18; radius: 9; color: modelData
                    border.color: win.macro && Qt.colorEqual(win.macro.color, modelData) ? "white" : "transparent"; border.width: 2
                    MouseArea { anchors.fill: parent; onClicked: Macros.setColor(win.macroUuid, modelData) }
                }
            }
        }
        ShowControlsCheck { text: qsTr("Trigger on Startup"); checked: win.macro ? win.macro.triggerOnStartup : false; onToggled: Macros.setTriggerOnStartup(win.macroUuid, checked) }
        ActionListEditor {
            id: editor
            Layout.fillWidth: true; Layout.fillHeight: true
            actions: { if (!Macros.list) return []; return Macros.actions(win.macroUuid) }
            onEdited: (list) => Macros.setActions(win.macroUuid, list)
        }
        RowLayout {
            Item { Layout.fillWidth: true }
            Button { implicitHeight: 24; text: qsTr("Trigger"); onClicked: Macros.trigger(win.macroUuid) }
            Button { implicitHeight: 24; text: qsTr("Done"); onClicked: win.close() }
        }
    }
}
