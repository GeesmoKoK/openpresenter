import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Toolbar Theme picker (SPEC §1.2): click a theme slide to restyle the selected presentation or slide.
Popup {
    id: pop
    objectName: "themePopover"
    signal editRequested(string path)
    property bool media: true
    property bool oneSlide: false
    property int cue: -1
    property var cues: cue >= 0 ? [cue] : []    // the selected slides
    width: 520; height: 520
    padding: 0
    onAboutToShow: { Themes.refresh(); if (cue < 0) oneSlide = false }
    background: Rectangle { color: Theme.panel; radius: 6; border.color: Theme.separator }

    function use(theme, slide) {
        if (!App.selectedPath) return
        EditorOps.beginSlideOp(App.selectedPath)
        try { (oneSlide ? cues : [-1]).forEach(c => Themes.apply(App.selectedPath, c, theme, slide, media)) } finally { EditorOps.endSlideOp() }
        pop.close()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true; Layout.margins: 6
            Text { text: qsTr("Themes"); color: Theme.text; font.pixelSize: Theme.body; font.weight: Font.DemiBold; Layout.leftMargin: 4 }
            Item { Layout.fillWidth: true }
            Repeater {
                model: [qsTr("All Slides"), pop.cues.length > 1 ? qsTr("Selected Slides") : qsTr("This Slide")]
                Button {
                    id: scope
                    background: Rectangle { radius: 4; color: scope.checked ? Theme.select : Theme.control }
                    required property int index
                    required property string modelData
                    text: modelData; font.pixelSize: Theme.small; implicitHeight: 24
                    checked: pop.oneSlide === (index === 1)
                    enabled: index === 0 || pop.cue >= 0
                    onClicked: pop.oneSlide = index === 1
                }
            }
            ToolButtonPP { iconName: "image"; showLabel: false; implicitWidth: 28; implicitHeight: 24; active: pop.media; ToolTip.text: qsTr("Apply Media Actions"); onClicked: pop.media = !pop.media }
            ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 28; implicitHeight: 24; ToolTip.text: qsTr("New Theme"); onClicked: { pop.close(); pop.editRequested(Themes.add("")) } }
        }
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.separator }
        Text {
            visible: Themes.themes.length === 0
            Layout.fillWidth: true; Layout.margins: 20
            horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
            text: qsTr("No themes yet. Click + to make one."); color: Theme.textDim; font.pixelSize: Theme.body
        }
        ListView {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 8
            clip: true; spacing: 10
            model: Themes.themes
            ScrollBar.vertical: ScrollBar {}
            delegate: Column {
                id: th
                required property var modelData
                width: ListView.view.width - 12
                spacing: 4
                RowLayout {
                    width: parent.width
                    Text { text: th.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: Theme.small; Layout.fillWidth: true; elide: Text.ElideRight }
                    ToolButtonPP { iconName: "edit"; showLabel: false; implicitWidth: 24; implicitHeight: 20; ToolTip.text: qsTr("Edit Theme"); onClicked: { pop.close(); pop.editRequested(th.modelData.path) } }
                }
                Flow {
                    width: parent.width; spacing: 6
                    Repeater {
                        model: th.modelData.slides
                        Column {
                            id: cell
                            required property string modelData
                            required property int index
                            readonly property bool isDefault: Themes.defaultTheme === th.modelData.path + "#" + index
                            Rectangle {
                                objectName: "themeSlide"
                                width: 150; height: 150 * 9 / 16; color: "black"
                                border.width: area.containsMouse ? 2 : 1; border.color: area.containsMouse ? Theme.select : Theme.separator
                                SlideView { anchors.fill: parent; anchors.margins: 1; path: th.modelData.path; cue: cell.index }
                                MouseArea {
                                    id: area
                                    anchors.fill: parent; hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: (m) => m.button === Qt.LeftButton ? pop.use(th.modelData.path, cell.index) : menu.popup()
                                }
                                Menu {
                                    id: menu
                                    MenuItem { text: qsTr("Apply to All Slides"); onTriggered: { pop.oneSlide = false; pop.use(th.modelData.path, cell.index) } }
                                    MenuItem { text: qsTr("Use for New Presentations"); checkable: true; checked: cell.isDefault
                                               onTriggered: Themes.setDefaultTheme(cell.isDefault ? "" : th.modelData.path, cell.index) }
                                    MenuSeparator {}
                                    MenuItem { text: qsTr("Delete Theme"); onTriggered: Themes.remove(th.modelData.path) }
                                }
                            }
                            Text { width: 150; textFormat: Text.PlainText; text: (cell.modelData || qsTr("Slide %1").arg(cell.index + 1)) + (cell.isDefault ? qsTr("  (default)") : ""); color: Theme.textDim; font.pixelSize: Theme.tiny; elide: Text.ElideRight }
                        }
                    }
                }
            }
        }
    }
}
