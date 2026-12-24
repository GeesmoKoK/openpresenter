import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Show Controls ▸ Props (SPEC §4.7): collection picker, prop grid (click = show/hide), transition.
Item {
    id: root
    function addItem() { Props.openEditor(Props.add()) }

    Connections {
        target: Props
        function onEditorRequested(uuid) {
            const w = editorComponent.createObject(root, { propUuid: uuid, prevPath: EditorOps.path, prevCue: EditorOps.cue })
            w.show(); w.raise()
        }
    }
    Component { id: editorComponent; PropsEditor {} }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 30; color: Theme.panelAlt
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6
                ShowControlsCombo {
                    id: coll
                    Layout.fillWidth: true; implicitHeight: 22; font.pixelSize: Theme.small
                    model: [qsTr("All Props")].concat(Props.collections.map(c => c.name)).concat([qsTr("New Collection…")])
                    currentIndex: Math.max(0, Props.collections.findIndex(c => c.uuid === Props.currentCollection) + 1)
                    onActivated: (i) => {
                        if (i === 0) Props.currentCollection = ""
                        else if (i > Props.collections.length) Props.addCollection(qsTr("Collection %1").arg(Props.collections.length + 1))
                        else Props.currentCollection = Props.collections[i - 1].uuid
                    }
                }
                ShowControlsButton {
                    iconName: "gear"; visible: Props.currentCollection !== ""
                    ToolTip.text: qsTr("Collection options")
                    onClicked: collMenu.popup()
                    Menu {
                        id: collMenu
                        readonly property var c: Props.collections.find(x => x.uuid === Props.currentCollection) || ({})
                        MenuItem { text: qsTr("Single Prop (showing one hides the others)"); checkable: true; checked: !!collMenu.c.singleProp; onTriggered: Props.setSingleProp(Props.currentCollection, checked) }
                        MenuItem { text: qsTr("Rename…"); onTriggered: { renameField.text = collMenu.c.name; renameDialog.target = "collection"; renameDialog.open() } }
                        MenuItem { text: qsTr("Delete Collection"); onTriggered: Props.removeCollection(Props.currentCollection) }
                    }
                }
                ShowControlsButton { objectName: "propsTransitionButton"; iconName: "transition"; iconSize: 13; tint: Theme.media; ToolTip.text: qsTr("Props Transition: ") + Transitions.label(Props.transition); onClicked: Screens.openWindow("transitions:props") }
                ShowControlsSpin {
                    objectName: "propsTransition"
                    value: Math.round(Props.transitionDuration * 10)
                    onValueModified: Props.transitionDuration = value / 10
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Props transition duration")
                }
            }
        }
        GridView {
            id: grid
            Layout.fillWidth: true; Layout.fillHeight: true
            Layout.margins: 4
            clip: true
            KeepPlace { view: grid; items: Props.list }
            cellWidth: Math.max(90, width / Math.max(1, Math.floor(width / 110)))
            cellHeight: cellWidth * 9 / 16 + 22
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                id: tile
                required property var modelData
                width: grid.cellWidth; height: grid.cellHeight
                Rectangle {
                    id: thumb
                    x: 3; y: 3; width: parent.width - 6; height: width * 9 / 16
                    color: "black"
                    border.width: 2
                    border.color: tile.modelData.active ? Theme.live : "transparent"
                    SlideView { anchors.fill: parent; anchors.margins: 2; path: Props.renderPath; cue: tile.modelData.index; transparent: true }
                    Rectangle { visible: tile.modelData.autoClear; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 3; width: 16; height: 16; radius: 8; color: "#B0000000"
                        Icon { anchors.centerIn: parent; name: "timers"; size: 11; color: Theme.text } }
                }
                Text {
                    anchors.top: thumb.bottom; anchors.topMargin: 2; width: parent.width; horizontalAlignment: Text.AlignHCenter
                    textFormat: Text.PlainText; text: tile.modelData.name; color: tile.modelData.active ? Theme.live : Theme.text; font.pixelSize: Theme.tiny; elide: Text.ElideRight
                }
                MouseArea {
                    id: ma
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (e) => e.button === Qt.RightButton ? ctx.popup() : Props.toggle(tile.modelData.uuid)
                }
                ActionDrag { area: ma; action: ({ type: "prop", target: tile.modelData.uuid, targetName: tile.modelData.name }) }
                Menu {
                    id: ctx
                    MenuItem { text: tile.modelData.active ? qsTr("Hide") : qsTr("Show"); onTriggered: Props.toggle(tile.modelData.uuid) }
                    MenuItem { text: qsTr("Edit…"); onTriggered: Props.openEditor(tile.modelData.uuid) }
                    MenuItem { text: qsTr("Rename…"); onTriggered: { renameField.text = tile.modelData.name; renameDialog.target = tile.modelData.uuid; renameDialog.open() } }
                    MenuItem { text: qsTr("Duplicate"); onTriggered: Props.duplicate(tile.modelData.uuid) }
                    MenuItem { text: qsTr("Auto Clear (%1 s)").arg(tile.modelData.autoClearDuration || 10); checkable: true; checked: tile.modelData.autoClear
                               onTriggered: Props.setAutoClear(tile.modelData.uuid, checked, tile.modelData.autoClearDuration || 10) }
                    Menu {
                        title: qsTr("Add To")
                        Repeater { model: Props.collections; MenuItem { text: modelData.name; onTriggered: Props.addToCollection(tile.modelData.uuid, modelData.uuid) } }
                    }
                    MenuItem { text: qsTr("Remove From Collection"); enabled: Props.currentCollection !== ""; onTriggered: Props.removeFromCollection(tile.modelData.uuid, Props.currentCollection) }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Delete"); onTriggered: { deleteDialog.target = tile.modelData.uuid; deleteDialog.open() } }
                }
            }
            Text { anchors.centerIn: parent; visible: grid.count === 0; text: qsTr("No props — click + to create one"); color: Theme.textDisabled; font.pixelSize: Theme.small }
        }
    }

    Dialog {
        id: deleteDialog
        objectName: "propDelete"
        property string target
        title: qsTr("Delete “%1”?").arg(Theme.plain((Props.allProps.find(p => p.uuid === target) || {}).name || ""))
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Yes | Dialog.Cancel
        Text { text: qsTr("This cannot be undone."); color: Theme.text }
        onAccepted: Props.remove(target)
    }
    Dialog {
        id: renameDialog
        objectName: "propRename"
        property string target
        title: qsTr("Rename")
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        ShowControlsField { id: renameField; objectName: "renameField"; width: 220; selectByMouse: true; onAccepted: renameDialog.accept() }
        onOpened: { renameField.selectAll(); renameField.forceActiveFocus() }
        onAccepted: target === "collection" ? Props.renameCollection(Props.currentCollection, renameField.text) : Props.rename(target, renameField.text)
    }
}
