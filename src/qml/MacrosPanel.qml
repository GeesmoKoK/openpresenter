import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Show Controls ▸ Macros (SPEC §4.12): collection drop-down, grid / table views, click = trigger.
Item {
    id: root
    property bool tableView: false
    property string flashing
    function addItem() { openEditor(Macros.add()) }
    function openEditor(uuid) { const w = editorComponent.createObject(root, { macroUuid: uuid }); w.show(); w.raise() }
    readonly property var palette: [["#E5484D", qsTr("Red")], ["#F5A623", qsTr("Orange")], ["#FFCC00", qsTr("Yellow")], ["#34C759", qsTr("Green")], ["#3CC46A", qsTr("Emerald")], ["#30B0C7", qsTr("Teal")],
                                    ["#3D8EF7", qsTr("Blue")], ["#5856D6", qsTr("Indigo")], ["#9B6BDF", qsTr("Purple")], ["#FF2D55", qsTr("Pink")], ["#8E8E93", qsTr("Gray")], ["#3A3A3D", qsTr("Dark Gray")]]
    Component { id: editorComponent; MacrosEditor {} }
    Connections {
        target: Macros
        function onTriggered(uuid) { root.flashing = uuid; flash.restart() }
        function onEditorRequested(uuid) { root.openEditor(uuid) }
    }
    Timer { id: flash; interval: 400; onTriggered: root.flashing = "" }

    component MacroMenu: Menu {
        property var m
        MenuItem { text: qsTr("Trigger"); onTriggered: Macros.trigger(m.uuid) }
        MenuItem { text: qsTr("Edit Actions…"); onTriggered: root.openEditor(m.uuid) }
        MenuItem { text: qsTr("Rename…"); onTriggered: { renameField.text = m.name; renameDialog.target = m.uuid; renameDialog.open() } }
        Menu {
            title: qsTr("Color")
            Repeater { model: root.palette; MenuItem { text: modelData[1]; swatch: modelData[0]; onTriggered: Macros.setColor(m.uuid, modelData[0]) } }
        }
        Menu {
            title: qsTr("Add Action")
            Repeater { model: Actions.actionTypes(); MenuItem { text: modelData.name; onTriggered: { Macros.addAction(m.uuid, Actions.newAction(modelData.type)); root.openEditor(m.uuid) } } }
        }
        MenuItem { text: qsTr("Remove Actions"); onTriggered: Macros.setActions(m.uuid, []) }
        MenuItem { text: qsTr("Trigger on Startup"); checkable: true; checked: m.triggerOnStartup; onTriggered: Macros.setTriggerOnStartup(m.uuid, checked) }
        Menu {
            title: qsTr("Add To")
            Repeater { model: Macros.collections; MenuItem { text: modelData.name; onTriggered: Macros.addToCollection(m.uuid, modelData.uuid) } }
        }
        MenuItem { text: qsTr("Remove From Collection"); enabled: Macros.currentCollection !== ""; onTriggered: Macros.removeFromCollection(m.uuid, Macros.currentCollection) }
        MenuItem { text: qsTr("Duplicate"); onTriggered: Macros.duplicate(m.uuid) }
        MenuSeparator {}
        MenuItem { text: qsTr("Delete"); onTriggered: Macros.remove(m.uuid) }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 30; color: Theme.panelAlt
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6
                ShowControlsCombo {
                    Layout.fillWidth: true; implicitHeight: 22; font.pixelSize: Theme.small
                    model: [qsTr("Default Collection")].concat(Macros.collections.map(c => c.name)).concat([qsTr("New Collection…")])
                    currentIndex: Math.max(0, Macros.collections.findIndex(c => c.uuid === Macros.currentCollection) + 1)
                    onActivated: (i) => {
                        if (i === 0) Macros.currentCollection = ""
                        else if (i > Macros.collections.length) Macros.addCollection(qsTr("Collection %1").arg(Macros.collections.length + 1))
                        else Macros.currentCollection = Macros.collections[i - 1].uuid
                    }
                }
                ShowControlsButton {
                    iconName: "gear"; visible: Macros.currentCollection !== ""
                    onClicked: collMenu.popup()
                    Menu {
                        id: collMenu
                        MenuItem { text: qsTr("Rename…"); onTriggered: { renameField.text = (Macros.collections.find(c => c.uuid === Macros.currentCollection) || {}).name || ""; renameDialog.target = "collection"; renameDialog.open() } }
                        MenuItem { text: qsTr("Delete Collection"); onTriggered: Macros.removeCollection(Macros.currentCollection) }
                    }
                }
            }
        }
        // grid view
        GridView {
            id: grid
            visible: !root.tableView
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 4
            clip: true
            model: Macros.list
            cellWidth: Math.max(76, width / Math.max(1, Math.floor(width / 84))); cellHeight: 76
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                id: cell
                required property var modelData
                width: grid.cellWidth; height: grid.cellHeight
                Rectangle {
                    anchors.fill: parent; anchors.margins: 3
                    color: root.flashing === cell.modelData.uuid ? Qt.lighter(cell.modelData.color, 1.5) : ma.pressed ? Qt.darker(cell.modelData.color, 1.3) : cell.modelData.color
                    border.color: ma.containsMouse ? Theme.text : "transparent"
                    MacrosGlyph { anchors.horizontalCenter: parent.horizontalCenter; y: 10; size: 24; color: Theme.ink(cell.modelData.color); kind: Macros.iconNames[cell.modelData.imageType] }
                    Text { anchors.bottom: parent.bottom; anchors.bottomMargin: 5; width: parent.width - 6; x: 3; horizontalAlignment: Text.AlignHCenter
                           textFormat: Text.PlainText; text: cell.modelData.name; color: Theme.ink(cell.modelData.color); font.pixelSize: Theme.tiny; elide: Text.ElideRight }
                    Icon { visible: cell.modelData.triggerOnStartup; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 3; name: "play"; size: 9; color: Theme.ink(cell.modelData.color) }
                }
                MouseArea {
                    id: ma
                    anchors.fill: parent; hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (e) => e.button === Qt.RightButton ? menu.popup() : Macros.trigger(cell.modelData.uuid)
                }
                ToolTip.visible: ma.containsMouse && cell.modelData.summary.length > 0
                ToolTip.delay: 700
                ToolTip.text: cell.modelData.summary
                ActionDrag { area: ma; action: ({ type: "macro", target: cell.modelData.uuid, targetName: cell.modelData.name }) }
                MacroMenu { id: menu; m: cell.modelData }
            }
        }
        // table view: name + assigned actions
        ListView {
            id: table
            visible: root.tableView
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            model: Macros.list
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: trow
                required property var modelData
                required property int index
                width: table.width; height: 36
                color: root.flashing === modelData.uuid ? Theme.highlight : index % 2 ? Theme.panel : Theme.panelAlt
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6
                    Rectangle { implicitWidth: 26; implicitHeight: 26; color: trow.modelData.color
                        MacrosGlyph { anchors.centerIn: parent; size: 15; color: Theme.ink(trow.modelData.color); kind: Macros.iconNames[trow.modelData.imageType] } }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 0
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: trow.modelData.name; color: Theme.text; font.pixelSize: Theme.body; elide: Text.ElideRight }
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: trow.modelData.summary || qsTr("No actions"); color: Theme.textDim; font.pixelSize: Theme.tiny; elide: Text.ElideRight }
                    }
                }
                MouseArea {
                    id: tma
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (e) => e.button === Qt.RightButton ? tmenu.popup() : Macros.trigger(trow.modelData.uuid)
                    onDoubleClicked: root.openEditor(trow.modelData.uuid)
                }
                ActionDrag { area: tma; action: ({ type: "macro", target: trow.modelData.uuid, targetName: trow.modelData.name }) }
                MacroMenu { id: tmenu; m: trow.modelData }
            }
        }
        Text { Layout.alignment: Qt.AlignHCenter; visible: grid.count === 0; text: qsTr("No macros — click + to add one"); color: Theme.textDisabled; font.pixelSize: Theme.small; Layout.bottomMargin: 40 }
        // footer: grid / table toggle (bottom-right)
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 26; color: Theme.toolbar
            Row {
                anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter
                ShowControlsButton { iconName: "grid"; active: !root.tableView; onClicked: root.tableView = false; ToolTip.text: qsTr("Grid") }
                ShowControlsButton { iconName: "list"; active: root.tableView; onClicked: root.tableView = true; ToolTip.text: qsTr("Table") }
            }
        }
    }

    Dialog {
        id: renameDialog
        objectName: "macroRename"
        property string target
        title: qsTr("Rename")
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        ShowControlsField { id: renameField; objectName: "renameField"; width: 220; selectByMouse: true; onAccepted: renameDialog.accept() }
        onOpened: { renameField.selectAll(); renameField.forceActiveFocus() }
        onAccepted: target === "collection" ? Macros.renameCollection(Macros.currentCollection, renameField.text) : Macros.rename(target, renameField.text)
    }
}
