import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// SPEC §1.2: Search Text Theme | Show Edit Reflow Bible More | Content Media Looks | Live | Audience Stage | Notifications Status
Rectangle {
    id: bar
    property string mode: "show"
    property bool mediaBinOpen: true
    property bool contentShown: false    // the Media Bin shows the Content folder
    signal contentRequested()
    readonly property alias textPopover: textPop
    readonly property bool audienceOn: Screens.audienceEnabled
    readonly property bool stageOn: Screens.stageEnabled
    signal modeRequested(string mode)
    signal searchRequested()
    signal moreRequested(string editor)
    property var cues: cue >= 0 ? [cue] : []   // every selected slide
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
        ToolButtonPP { text: qsTr("Text"); iconName: "text"; showLabel: !bar.compact; objectName: "textButton"; enabled: bar.mode === "show" && App.selectedPath !== ""; onClicked: textPop.open(); TextPopover { id: textPop; cue: bar.cue; cues: bar.cues; y: parent.height + 4 } }
        ToolButtonPP { text: qsTr("Theme"); iconName: "theme"; showLabel: !bar.compact; objectName: "themeButton"; onClicked: themePop.open(); enabled: bar.mode !== "theme"; ThemePopover { id: themePop; cue: bar.cue; cues: bar.cues; y: parent.height + 4; onEditRequested: (p) => bar.themeRequested(p) } }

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

        ToolButtonPP { objectName: "contentButton"; text: qsTr("Content"); iconName: "content"; active: bar.mediaBinOpen && bar.contentShown; showLabel: !bar.compact; onClicked: bar.contentRequested(); ToolTip.text: qsTr("Content folder in the Media Bin") }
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
        ToolButtonPP {
            objectName: "notificationsButton"
            text: qsTr("Notifications"); iconName: "bell"; showLabel: !bar.compact
            onClicked: { notePop.open(); Notifications.markRead() }
            Rectangle { visible: Notifications.unread > 0; width: 8; height: 8; radius: 4; color: Theme.err; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 5 }
            Popup {
                id: notePop
                objectName: "notificationsPopover"
                y: parent.height + 4; x: parent.width - width
                width: 360; height: Math.min(420, Math.max(90, list.contentHeight + 50))
                padding: 0
                background: Rectangle { color: Theme.panel; radius: 6; border.color: Theme.separator }
                ColumnLayout {
                    anchors.fill: parent; spacing: 0
                    RowLayout {
                        Layout.fillWidth: true; Layout.margins: 8
                        Text { text: qsTr("Notifications"); color: Theme.text; font.pixelSize: Theme.body; font.weight: Font.DemiBold; Layout.fillWidth: true }
                        Button { text: qsTr("Clear"); implicitHeight: 22; font.pixelSize: Theme.small; enabled: Notifications.items.length > 0; onClicked: Notifications.clear() }
                    }
                    ListView {
                        id: list
                        Layout.fillWidth: true; Layout.fillHeight: true
                        clip: true
                        model: Notifications.items
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Rectangle {
                            required property var modelData
                            width: list.width; height: Math.max(34, msg.implicitHeight + 16)
                            color: "transparent"
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
                            Icon { id: ic; x: 10; anchors.verticalCenter: parent.verticalCenter; size: 14; name: "warning"; color: modelData.kind === "media" ? Theme.warn : Theme.err }
                            Text {
                                id: msg
                                anchors { left: ic.right; leftMargin: 8; right: when.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                                text: modelData.text; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: Theme.small; wrapMode: Text.Wrap
                            }
                            Text { id: when; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: Qt.formatTime(modelData.time, "HH:mm"); color: Theme.textDim; font.pixelSize: Theme.tiny }
                        }
                        Text { anchors.centerIn: parent; visible: list.count === 0; text: qsTr("No notifications"); color: Theme.textDisabled; font.pixelSize: Theme.body }
                    }
                }
            }
        }
        ToolButtonPP { text: qsTr("Status"); iconName: "user"; showLabel: !bar.compact; ToolTip.text: qsTr("Workspace: %1").arg(App.proRoot); onClicked: settingsWindow.openTab("library") }
    }
}
