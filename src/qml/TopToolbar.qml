import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Ambon

// SPEC §1.2: Search Text Theme | Show Edit Reflow Bible More | Content Media Looks | Live | Audience Stage | Notifications Status
Rectangle {
    id: bar
    property string mode: "show"
    property bool mediaBinOpen: true
    readonly property bool audienceOn: Screens.audienceEnabled
    readonly property bool stageOn: Screens.stageEnabled
    signal modeRequested(string mode)
    signal searchRequested()
    signal moreRequested(string editor)
    property int cue: -1                 // slide the Theme picker can restyle alone
    signal themeRequested(string path)   // "" = whichever was open last
    color: Theme.toolbar
    implicitHeight: Theme.toolbarHeight
    readonly property bool compact: width < 1440
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8; anchors.rightMargin: 8
        spacing: 2

        ToolButtonPP { text: qsTr("Search"); iconName: "search"; showLabel: !bar.compact; onClicked: bar.searchRequested() }
        ToolButtonPP { text: qsTr("Text"); iconName: "text"; showLabel: !bar.compact }
        ToolButtonPP { text: qsTr("Theme"); iconName: "theme"; showLabel: !bar.compact; objectName: "themeButton"; onClicked: themePop.open(); enabled: bar.mode !== "theme"; ThemePopover { id: themePop; cue: bar.cue; y: parent.height + 4; onEditRequested: (p) => bar.themeRequested(p) } }

        Item { Layout.fillWidth: true }

        // mode segmented control
        Rectangle {
            radius: Theme.radius + 1
            color: Theme.control
            implicitWidth: modes.implicitWidth + 4
            implicitHeight: Theme.toolbarHeight - 8
            Row {
                id: modes
                anchors.centerIn: parent
                spacing: 0
                Repeater {
                    model: [{ m: "show", t: qsTr("Show"), i: "show" }, { m: "edit", t: qsTr("Edit"), i: "edit" },
                            { m: "reflow", t: qsTr("Reflow"), i: "reflow" }, { m: "bible", t: qsTr("Bible"), i: "bible" }]
                    ToolButtonPP {
                        objectName: "mode_" + modelData.m
                        text: modelData.t; iconName: modelData.i
                        active: bar.mode === modelData.m
                        showLabel: !bar.compact
                        onClicked: bar.modeRequested(modelData.m)
                    }
                }
                ToolButtonPP {
                    text: qsTr("More"); iconName: "more"; showLabel: !bar.compact
                    onClicked: moreMenu.popup()
                    Menu {
                        id: moreMenu
                        MenuItem { text: qsTr("Stage Editor"); onTriggered: { bar.moreRequested("stage"); Screens.openWindow("stageEditor") } }
                        MenuItem { text: qsTr("Theme Editor"); onTriggered: bar.themeRequested("") }
                        MenuItem { text: qsTr("CCLI Editor"); onTriggered: bar.moreRequested("ccli") }
                        MenuItem { text: qsTr("Props Editor"); onTriggered: bar.moreRequested("props") }
                        MenuItem { text: qsTr("Masks Editor"); onTriggered: { bar.moreRequested("masks"); Screens.openWindow("masks") } }
                    }
                }
            }
        }

        Item { Layout.fillWidth: true }

        ToolButtonPP { objectName: "mediaToggle"; text: qsTr("Media"); iconName: "media"; active: bar.mediaBinOpen; showLabel: !bar.compact; onClicked: bar.mediaBinOpen = !bar.mediaBinOpen }
        ToolButtonPP { objectName: "looksButton"; text: qsTr("Looks"); iconName: "looks"; showLabel: !bar.compact; onClicked: looksPop.open(); LooksPopover { id: looksPop; y: parent.height + 4 } }
        Rectangle { width: 1; height: 30; color: Theme.highlight }
        ToolButtonPP {
            objectName: "captureButton"
            text: Capture.active ? Qt.formatTime(new Date(0, 0, 0, 0, 0, Capture.elapsed), "HH:mm:ss") : qsTr("Live"); iconName: "live"; showLabel: !bar.compact || Capture.active
            active: Capture.active
            ToolTip.text: Capture.error
            onClicked: captureMenu.popup()
            Rectangle { visible: Capture.status !== "off"; width: 6; height: 6; radius: 3; color: Capture.statusColor; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 5 }
            Menu {
                id: captureMenu
                MenuItem { text: Capture.active ? qsTr("Stop Capture") : qsTr("Start Capture"); onTriggered: Capture.active ? Capture.stop() : Capture.start() }
                MenuItem { text: qsTr("Capture Settings…"); onTriggered: Screens.openWindow("capture") }
            }
        }
        Rectangle { width: 1; height: 30; color: Theme.highlight }
        ToolButtonPP {
            text: qsTr("Audience"); iconName: "audience"; showLabel: !bar.compact
            active: bar.audienceOn; tint: bar.audienceOn ? Theme.text : Theme.textDisabled
            onClicked: Screens.audienceEnabled = !Screens.audienceEnabled
            Rectangle { width: 6; height: 6; radius: 3; color: bar.audienceOn ? Theme.on : Theme.textDisabled; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 5 }
        }
        ToolButtonPP {
            text: qsTr("Stage"); iconName: "stage"; showLabel: !bar.compact
            active: bar.stageOn; tint: bar.stageOn ? Theme.text : Theme.textDisabled
            onClicked: Screens.stageEnabled = !Screens.stageEnabled
            Rectangle { width: 6; height: 6; radius: 3; color: bar.stageOn ? Theme.on : Theme.textDisabled; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 5 }
        }
        Rectangle { width: 1; height: 30; color: Theme.highlight }
        ToolButtonPP { text: qsTr("Status"); iconName: "user"; showLabel: !bar.compact; ToolTip.text: qsTr("Workspace: %1").arg(App.proRoot); onClicked: settingsWindow.openTab("library") }
    }
}
