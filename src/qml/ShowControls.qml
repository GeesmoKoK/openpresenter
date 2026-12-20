import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Ambon

// Show Controls (SPEC §1.7): Audio, Stage, Timers, Messages, Props, Macros.
Rectangle {
    id: root
    color: Theme.panel
    property int current: 1
    readonly property var tabs: [{ i: "audio", t: qsTr("Audio") }, { i: "stage", t: qsTr("Stage") }, { i: "timers", t: qsTr("Timers") },
                                 { i: "messages", t: qsTr("Messages") }, { i: "props", t: qsTr("Props") }, { i: "macros", t: qsTr("Macros") }]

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
                    ToolButtonPP {
                        objectName: "showTab_" + modelData.i
                        iconName: modelData.i; showLabel: false
                        implicitWidth: 40; implicitHeight: 28
                        active: root.current === index
                        onClicked: root.current = index
                        ToolTip.text: modelData.t
                    }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
        }
        StackLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            currentIndex: root.current
            // Audio
            AudioBin {}
            // Stage
            Item {
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 10
                    spacing: 6
                    Text { text: qsTr("Current Slide"); color: Theme.textDim; font.pixelSize: Theme.small }
                    Text { Layout.fillWidth: true; text: App.liveText; color: Theme.text; wrapMode: Text.Wrap; font.pixelSize: Theme.body; maximumLineCount: 6; elide: Text.ElideRight }
                    Text { text: qsTr("Next Slide"); color: Theme.textDim; font.pixelSize: Theme.small }
                    Text { Layout.fillWidth: true; text: App.nextText; color: Theme.textDim; wrapMode: Text.Wrap; font.pixelSize: Theme.body; maximumLineCount: 6; elide: Text.ElideRight }
                    Item { Layout.fillHeight: true }
                    Text { text: qsTr("Stage Message"); color: Theme.textDim; font.pixelSize: Theme.small }
                    RowLayout {
                        TextField { id: stageMsg; objectName: "stageMessage"; Layout.fillWidth: true; color: Theme.text; background: Rectangle { radius: 4; color: Theme.control } }
                        Button { text: App.stageMessage.length ? qsTr("Hide") : qsTr("Show"); onClicked: App.stageMessage = App.stageMessage.length ? "" : stageMsg.text }
                    }
                }
            }
            Placeholder { text: qsTr("Timers") }
            Placeholder { text: qsTr("Messages") }
            Placeholder { text: qsTr("Props") }
            Placeholder { text: qsTr("Macros") }
        }
    }

    component Placeholder: Item {
        property string text
        Text { anchors.centerIn: parent; text: parent.text; color: Theme.textDisabled; font.pixelSize: Theme.body }
    }
}
