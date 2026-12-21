import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Ambon

// Presentation header + slide view (Grid / Table / Easy) + footer (SPEC §1.4, §1.5).
Rectangle {
    id: root
    color: Theme.window
    property string path: App.selectedPath
    property string viewMode: "grid"
    property int columns: 4
    property int selectedRow: -1
    signal editSlide(int cue)

    SlidesModel { id: slides; path: root.path }
    // a playlist item's arrangement overrides the document's selected one
    Connections {
        target: App
        function onSelectionChanged() {
            Qt.callLater(() => {
                const it = App.selectedItem >= 0 ? App.playlistItems[App.selectedItem] : null
                if (it && it.arrangement && it.path === root.path) slides.arrangement = it.arrangement
            })
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // header
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.headerHeight
            color: Theme.toolbar
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 6
                spacing: 8
                Text {
                    text: root.path ? DocStore.name(root.path) : ""
                    color: Theme.text; font.family: Theme.font; font.pixelSize: 13; font.weight: Font.DemiBold
                    elide: Text.ElideRight; Layout.fillWidth: true
                }
                Text {
                    visible: slides.arrangement !== ""
                    text: arrangementBar.arrangementName
                    color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.small
                }
                ToolButtonPP {
                    id: destBtn
                    objectName: "destination"
                    property bool ann: Screens.isAnnouncement(root.path)
                    Connections { target: DocStore; function onDocumentChanged() { destBtn.ann = Screens.isAnnouncement(root.path) } }
                    Connections { target: root; function onPathChanged() { destBtn.ann = Screens.isAnnouncement(root.path) } }
                    iconName: "target"; showLabel: false; implicitWidth: 30; tint: ann ? Theme.announce : Theme.text
                    ToolTip.text: qsTr("Destination: %1").arg(ann ? qsTr("Announcements") : qsTr("Presentation"))
                    onClicked: destMenu.popup()
                    Menu {
                        id: destMenu
                        MenuItem { text: qsTr("Presentation"); onTriggered: Screens.setDestination(root.path, false) }
                        MenuItem { text: qsTr("Announcements"); onTriggered: Screens.setDestination(root.path, true) }
                    }
                }
                ToolButtonPP { iconName: "transition"; showLabel: false; implicitWidth: 30; tint: Theme.live; ToolTip.text: qsTr("Transition"); onClicked: Screens.openWindow("transitions:presentation") }
                ToolButtonPP { iconName: "arrangement"; showLabel: false; implicitWidth: 30; active: arrangementBar.visible; onClicked: arrangementBar.visible = !arrangementBar.visible; ToolTip.text: qsTr("Arrangements") }
                ToolButtonPP { iconName: "timeline"; showLabel: false; implicitWidth: 30; ToolTip.text: qsTr("Timeline") }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
        }

        // arrangement strip (ArrangementStrip.qml: menu, manager, drag group tokens)
        ArrangementStrip {
            id: arrangementBar
            visible: false
            Layout.fillWidth: true
            slides: slides
            path: root.path
        }

        // slides
        GridView {
            id: grid
            objectName: "slideGrid"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            visible: root.viewMode !== "table"
            model: slides
            leftMargin: 10; topMargin: 10; rightMargin: 10
            readonly property real tileW: Math.floor((width - 20) / root.columns)
            cellWidth: tileW
            cellHeight: (tileW - 10) * 9 / 16 + 20 + 10
            ScrollBar.vertical: ScrollBar {}
            delegate: SlideTile {
                width: grid.cellWidth - 10
                height: grid.cellHeight - 10
                path: root.path
                cue: model.cue
                number: model.number
                group: model.group
                groupColor: model.groupColor
                label: model.label
                labelColor: model.labelColor || "transparent"
                hotKey: model.hotKey
                enabled: model.enabled
                live: App.livePath === root.path && App.liveCue === model.cue
                selected: root.selectedRow === index
                onClicked: (m) => {
                    root.selectedRow = index
                    if (m.button === Qt.LeftButton) App.trigger(root.path, model.cue)
                    else { ctx.cue = model.cue; ctx.popup() }
                }
                onDoubleClicked: root.editSlide(model.cue)
            }
        }

        ListView {
            id: table
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.viewMode === "table"
            clip: true
            model: slides
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                width: table.width; height: 96
                color: index % 2 ? Theme.panel : Theme.panelAlt
                border.color: App.livePath === root.path && App.liveCue === model.cue ? Theme.live : "transparent"
                border.width: 2
                Rectangle { width: 6; height: parent.height; color: model.groupColor }
                SlideView { id: tv; x: 12; y: 6; height: parent.height - 12; width: height * 16 / 9; path: root.path; cue: model.cue }
                Text {
                    anchors { left: tv.right; leftMargin: 12; right: notesText.left; top: parent.top; topMargin: 8; bottom: parent.bottom }
                    text: model.text; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.body
                    wrapMode: Text.Wrap; elide: Text.ElideRight
                }
                Text {
                    id: notesText
                    width: parent.width * 0.25
                    anchors { right: parent.right; rightMargin: 10; top: parent.top; topMargin: 8; bottom: parent.bottom }
                    text: model.notes; color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.small
                    wrapMode: Text.Wrap; elide: Text.ElideRight
                }
                MouseArea { anchors.fill: parent; onClicked: App.trigger(root.path, model.cue); onDoubleClicked: root.editSlide(model.cue) }
            }
        }

        // footer
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.footerHeight
            color: Theme.toolbar
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.separator }
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 8
                spacing: 4
                ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 28; implicitHeight: 24; enabled: root.path.length > 0
                    onClicked: { SlideOps.addSlide(root.path, ""); } ToolTip.text: qsTr("New Slide") }
                TransitionButton { objectName: "slideTransition"; which: "slide" }
                Text { text: qsTr("Dissolve  0.5s"); color: Theme.textDim; font.pixelSize: Theme.small }
                Item { Layout.fillWidth: true }
                ToolButtonPP { objectName: "viewGrid"; iconName: "grid"; showLabel: false; implicitWidth: 28; implicitHeight: 24; active: root.viewMode === "grid"; onClicked: root.viewMode = "grid" }
                ToolButtonPP { objectName: "viewTable"; iconName: "list"; showLabel: false; implicitWidth: 28; implicitHeight: 24; active: root.viewMode === "table"; onClicked: root.viewMode = "table" }
                ToolButtonPP { objectName: "viewEasy"; iconName: "easy"; showLabel: false; implicitWidth: 28; implicitHeight: 24; active: root.viewMode === "easy"; onClicked: root.viewMode = "easy" }
                ToolButtonPP { iconName: "dots"; showLabel: false; implicitWidth: 28; implicitHeight: 24 }
                Slider {
                    objectName: "zoomSlider"
                    implicitWidth: 110
                    from: 12; to: 2; stepSize: 1
                    value: root.columns
                    onMoved: root.columns = value
                }
            }
        }
    }

    Menu {
        id: ctx
        property int cue: -1
        MenuItem { text: qsTr("Edit Slide"); onTriggered: root.editSlide(ctx.cue) }
        MenuSeparator {}
        MenuItem { text: qsTr("Duplicate"); onTriggered: SlideOps.duplicateSlide(root.path, ctx.cue) }
        MenuItem { text: qsTr("Delete"); onTriggered: SlideOps.deleteSlide(root.path, ctx.cue) }
        MenuSeparator {}
        Menu {
            title: qsTr("Group")
            Repeater {
                model: slides.groups
                MenuItem { text: modelData.name; onTriggered: SlideOps.setGroup(root.path, ctx.cue, modelData.uuid) }
            }
            MenuSeparator {}
            MenuItem { text: qsTr("New Group…"); onTriggered: newGroup.open() }
        }
        MenuItem { text: qsTr("Actions & Go to Next Timer…"); onTriggered: { slideActions.path = root.path; slideActions.cue = ctx.cue; slideActions.show(); slideActions.raise() } }
        MenuItem { text: qsTr("Enable / Disable Slide"); onTriggered: SlideOps.toggleEnabled(root.path, ctx.cue) }
        MenuItem { text: qsTr("Copy Text"); onTriggered: SlideOps.copyText(root.path, ctx.cue) }
    }

    Dialog {
        id: newGroup
        title: qsTr("New Group")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: groupName; placeholderText: qsTr("Name"); width: 220 }
        onAccepted: { SlideOps.newGroup(root.path, ctx.cue, groupName.text); groupName.text = "" }
    }

    Keys.onPressed: (e) => { if (e.key === Qt.Key_Delete && selectedRow >= 0) SlideOps.deleteSlide(root.path, slides.cueAt(selectedRow)) }

    ActionsSlideWindow { id: slideActions; objectName: "slideActions" }
}
