import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import OpenPresenter

// Configure Clear Groups (SPEC §4.4): list (left) + name, icon, tint and the layers each group clears.
ShowControlsWindow {
    id: win
    width: 640; height: 440
    title: qsTr("Configure Clear Groups")
    property string selected: ClearGroups.list.length ? (ClearGroups.list.find(g => g.uuid === pick) ? pick : ClearGroups.list[0].uuid) : ""
    property string pick
    readonly property var group: ClearGroups.list.find(g => g.uuid === selected) || null
    readonly property var elements: [["music", qsTr("Music")], ["effects", qsTr("Audio Effects")], ["messages", qsTr("Messages")], ["props", qsTr("Props")],
                                     ["announcements", qsTr("Announcements")], ["presentation", qsTr("Presentation")], ["media", qsTr("Presentation Media")],
                                     ["videoInput", qsTr("Video Input")]]
    readonly property var tints: ["#E5484D", "#F5A623", "#FFCC00", "#34C759", "#30B0C7", "#3D8EF7", "#5856D6", "#9B6BDF", "#FF2D55", "#FFFFFF"]

    RowLayout {
        anchors.fill: parent; anchors.margins: 10
        spacing: 10
        ColumnLayout {
            Layout.preferredWidth: 190; Layout.fillHeight: true
            RowLayout {
                Text { text: qsTr("Clear Groups"); color: Theme.textDim; font.pixelSize: Theme.small; Layout.fillWidth: true }
                ShowControlsButton { iconName: "plus"; onClicked: win.pick = ClearGroups.add(); ToolTip.text: qsTr("New Clear Group") }
            }
            ListView {
                id: list
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                model: ClearGroups.list
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    width: list.width; height: 28
                    color: win.selected === modelData.uuid ? Theme.highlight : index % 2 ? Theme.panel : Theme.panelAlt
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 6
                        MacrosGlyph { size: 15; kind: ClearGroups.iconNames[modelData.imageType]; color: modelData.tinted ? modelData.tint : Theme.text }
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.name; color: Theme.text; font.pixelSize: Theme.body; elide: Text.ElideRight }
                    }
                    MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: (e) => { list.forceActiveFocus(); win.pick = modelData.uuid;   // a name being typed is saved first
                             if (e.button === Qt.RightButton) ctx.popup() } }
                    Menu {
                        id: ctx
                        MenuItem { text: qsTr("Trigger"); onTriggered: ClearGroups.trigger(modelData.uuid) }
                        MenuItem { text: qsTr("Move Up"); enabled: index > 0; onTriggered: ClearGroups.move(index, index - 1) }
                        MenuItem { text: qsTr("Move Down"); enabled: index < list.count - 1; onTriggered: ClearGroups.move(index, index + 1) }
                        MenuItem { text: qsTr("Delete"); onTriggered: ClearGroups.remove(modelData.uuid) }
                    }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            visible: win.group !== null
            spacing: 6
            GridLayout {
                columns: 2; columnSpacing: 8; rowSpacing: 6
                Text { text: qsTr("Name"); color: Theme.textDim; font.pixelSize: Theme.small }
                ShowControlsField { Layout.fillWidth: true; implicitHeight: 24; text: win.group ? win.group.name : ""; onEditingFinished: ClearGroups.rename(win.selected, text) }
                Text { text: qsTr("Icon"); color: Theme.textDim; font.pixelSize: Theme.small }
                RowLayout {
                    Rectangle { implicitWidth: 30; implicitHeight: 30; color: Theme.control
                        MacrosGlyph { anchors.centerIn: parent; size: 18; kind: win.group ? ClearGroups.iconNames[win.group.imageType] : ""; color: win.group && win.group.tinted ? win.group.tint : Theme.text } }
                    ShowControlsCombo { implicitHeight: 24; Layout.fillWidth: true; font.pixelSize: Theme.small; model: ClearGroups.iconNames; currentIndex: win.group ? win.group.imageType : 0; onActivated: ClearGroups.setIcon(win.selected, currentIndex) }
                }
                Text { text: qsTr("Tint"); color: Theme.textDim; font.pixelSize: Theme.small }
                RowLayout {
                    ShowControlsCheck { checked: win.group ? win.group.tinted : false; onToggled: ClearGroups.setTint(win.selected, checked, win.group.tint) }
                    Repeater {
                        model: win.tints
                        Rectangle { implicitWidth: 16; implicitHeight: 16; color: modelData
                            border.color: win.group && Qt.colorEqual(win.group.tint, modelData) ? Theme.select : "transparent"; border.width: 2
                            MouseArea { anchors.fill: parent; onClicked: ClearGroups.setTint(win.selected, true, modelData) } }
                    }
                }
            }
            Text { text: qsTr("Clears"); color: Theme.textDim; font.pixelSize: Theme.small; Layout.topMargin: 6 }
            GridLayout {
                columns: 2; columnSpacing: 16; rowSpacing: 0
                Repeater {
                    model: win.elements
                    RowLayout {
                        ShowControlsCheck { text: modelData[1]; font.pixelSize: Theme.small; checked: win.group ? !!win.group.elements[modelData[0]] : false; onToggled: ClearGroups.setElement(win.selected, modelData[0], checked) }
                        ShowControlsButton {
                            visible: modelData[0] === "presentation" || modelData[0] === "announcements"
                            iconName: "gear"
                            readonly property string key: modelData[0] === "presentation" ? "stopPresentationTimeline" : "stopAnnouncementsTimeline"
                            active: win.group ? !!win.group.elements[key] : false
                            onClicked: ClearGroups.setElement(win.selected, key, !active)
                            ToolTip.text: active ? qsTr("Also stops the timeline (on)") : qsTr("Also stop the timeline")
                        }
                    }
                }
            }
            ShowControlsCheck { text: qsTr("Hide button under preview"); font.pixelSize: Theme.small; checked: win.group ? win.group.hidden : false; onToggled: ClearGroups.setHidden(win.selected, checked) }
            ShowControlsCheck { text: qsTr("Next slide click re-shows presentation from start"); font.pixelSize: Theme.small; checked: win.group ? win.group.nextSlide : false; onToggled: ClearGroups.setNextSlide(win.selected, checked) }
            Item { Layout.fillHeight: true }
            RowLayout {
                Button { implicitHeight: 24; text: qsTr("Test"); onClicked: ClearGroups.trigger(win.selected) }
                Item { Layout.fillWidth: true }
                Button { implicitHeight: 24; text: qsTr("Done"); onClicked: win.close() }
            }
        }
    }
}
