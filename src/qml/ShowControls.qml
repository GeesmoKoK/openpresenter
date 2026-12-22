import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Show Controls (SPEC §1.7): Audio, Stage, Timers, Messages, Props, Macros.
Rectangle {
    id: root
    objectName: "showControls"
    color: Theme.panel
    property int current: 1
    readonly property var tabs: [{ i: "audio", t: qsTr("Audio") }, { i: "stage", t: qsTr("Stage") }, { i: "timers", t: qsTr("Timers") },
                                 { i: "messages", t: qsTr("Messages") }, { i: "props", t: qsTr("Props") }, { i: "macros", t: qsTr("Macros") }]

    // windows opened from menus / the clear row
    Connections { target: ClearGroups; function onConfigureRequested() { root.openWindow(clearGroupsWindow) } }
    Connections { target: Actions; function onTabRequested(t) { const i = root.tabs.findIndex(x => x.i === t); if (i >= 0) root.current = i } }
    Connections { target: CalendarSchedule; function onWindowRequested() { root.openWindow(calendarWindow) } }
    Component { id: clearGroupsWindow; ClearGroupsWindow {} }
    Component { id: calendarWindow; CalendarWindow {} }
    property var windows: ({})
    function openWindow(c) {
        if (!windows[c]) windows[c] = c.createObject(root)
        windows[c].show(); windows[c].raise(); windows[c].requestActivate()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 34; color: Theme.toolbar
            Row {
                anchors.centerIn: parent
                spacing: 2
                Repeater {
                    model: root.tabs
                    ShowControlsButton {
                        iconSize: 17
                        objectName: "showTab_" + modelData.i
                        iconName: modelData.i
                        implicitWidth: 40; implicitHeight: 28
                        active: root.current === index
                        onClicked: root.current = index
                        ToolTip.text: modelData.t
                    }
                }
            }
            // "+" adds an item to the current tab (SPEC §1.7)
            ShowControlsButton {
                iconSize: 17
                anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter
                objectName: "showControlsAdd"
                iconName: "plus"
                implicitWidth: 28; implicitHeight: 26
                visible: !!stack.children[root.current] && typeof stack.children[root.current].addItem === "function"
                onClicked: stack.children[root.current].addItem()
                ToolTip.text: qsTr("New")
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
        }
        StackLayout {
            id: stack
            Layout.fillWidth: true; Layout.fillHeight: true
            currentIndex: root.current
            // Audio
            AudioBin {}
            // Stage (layout picker per stage screen + stage message)
            StageControls {}
            TimersPanel {}
            MessagesPanel {}
            PropsPanel {}
            MacrosPanel {}
        }
    }
}
