import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Right column top: Preview, screen picker, Clear row, Transport (SPEC §1.6).
Rectangle {
    id: root
    color: Theme.panel
    property string transportLayer: "media"
    property int endSeconds: Prefs.value("transport/secondsFromEnd", 0)   // where the go-to-end button jumps to
    implicitHeight: col.implicitHeight

    function fmt(ms) {
        if (!ms || ms < 0) ms = 0
        const s = Math.floor(ms / 1000)
        return Math.floor(s / 60) + ":" + ("0" + (s % 60)).slice(-2)
    }

    component ClearButton: AbstractButton {
        id: cb
        property string iconName
        property bool layerActive: false
        property color layerColor: Theme.live
        implicitWidth: 30; implicitHeight: 30
        Layout.fillWidth: true; Layout.minimumWidth: 20; Layout.maximumWidth: 30   // a narrow column takes from these, not from Clear All
        hoverEnabled: true
        background: Rectangle { color: cb.down ? Theme.controlPressed : cb.hovered ? Theme.controlHover : Theme.control }
        contentItem: Item {
            Icon { anchors.centerIn: parent; name: cb.iconName; size: 16; color: cb.layerActive ? Theme.iconActive : Theme.iconIdle }
            Rectangle { visible: cb.layerActive; anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter; width: 14; height: 2; color: cb.layerColor }
        }
        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: text
    }

    ColumnLayout {
        id: col
        anchors.fill: parent
        spacing: 0

        ScreensPreview { Layout.fillWidth: true }

        // clear row
        RowLayout {
            Layout.fillWidth: true; Layout.margins: 6; Layout.topMargin: 2
            spacing: 4
            // main clear group (default "Clear All"); right-click ▸ Configure Clear Groups… (SPEC §4.4)
            AbstractButton {
                id: clearAllBtn
                objectName: "clearAll"
                readonly property var group: ClearGroups.list.length ? ClearGroups.list[0] : null
                readonly property color tint: group && group.tinted ? group.tint : Theme.control
                Layout.fillWidth: true
                Layout.minimumWidth: contentItem.implicitWidth
                implicitHeight: 30
                hoverEnabled: true
                onClicked: group ? ClearGroups.trigger(group.uuid) : App.clearAll()
                background: Rectangle { color: clearAllBtn.down ? Qt.darker(clearAllBtn.tint, 1.3) : clearAllBtn.hovered ? Qt.lighter(clearAllBtn.tint, 1.1) : clearAllBtn.tint }
                readonly property color ink: Theme.ink(tint)
                contentItem: Item {
                  implicitWidth: clearName.implicitWidth + 30
                  Row {
                    anchors.centerIn: parent
                    spacing: 6
                    MacrosGlyph { kind: clearAllBtn.group ? ClearGroups.iconNames[clearAllBtn.group.imageType] : "All"; size: 13; color: clearAllBtn.ink; anchors.verticalCenter: parent.verticalCenter }
                    Text { id: clearName; textFormat: Text.PlainText; text: clearAllBtn.group ? clearAllBtn.group.name : qsTr("Clear All"); color: clearAllBtn.ink; font.pixelSize: Theme.body; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter }
                  }
                }
                ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: (group ? group.name : qsTr("Clear All")) + " (F1)"
                MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: clearMenu.popup() }
                Menu { id: clearMenu; MenuItem { text: qsTr("Configure Clear Groups…"); onTriggered: ClearGroups.configure() } }
            }
            Repeater {   // additional user clear groups
                model: ClearGroups.list.slice(1).filter(g => !g.hidden)
                AbstractButton {
                    id: cgb
                    implicitWidth: 30; implicitHeight: 30
                    hoverEnabled: true
                    onClicked: ClearGroups.trigger(modelData.uuid)
                    background: Rectangle { color: cgb.down ? Theme.controlPressed : cgb.hovered ? Theme.controlHover : Theme.control }
                    contentItem: Item { MacrosGlyph { anchors.centerIn: parent; size: 15; kind: ClearGroups.iconNames[modelData.imageType]; color: modelData.tinted ? modelData.tint : Theme.iconActive } }
                    ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: modelData.name
                    MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: clearMenu.popup() }
                }
            }
            ClearButton { objectName: "clearAudio"; iconName: "audio"; text: qsTr("Clear Audio (F5)"); layerActive: App.audioSource.length > 0; onClicked: App.clearAudio() }
            ClearButton { objectName: "clearMessages"; iconName: "messages"; text: qsTr("Clear Messages (F6)"); layerActive: Messages.anyActive; onClicked: App.clearRequested("messages") }
            ClearButton { objectName: "clearProps"; iconName: "props"; text: qsTr("Clear Props (F4)"); layerActive: Props.anyActive; onClicked: App.clearRequested("props") }
            ClearButton { objectName: "clearAnnouncements"; iconName: "announcements"; text: qsTr("Clear Announcements (F7)"); layerColor: Theme.announce; layerActive: Screens.announcementSlide >= 0 || !!MediaEngine.announcement.id; onClicked: App.clearRequested("announcements") }
            ClearButton { objectName: "clearSlide"; iconName: "slide"; text: qsTr("Clear Slide (F2)"); layerActive: App.slideLayer; onClicked: App.clearSlide() }
            ClearButton { objectName: "clearMedia"; iconName: "media"; text: qsTr("Clear Media (F3)"); layerActive: App.mediaSource.length > 0; layerColor: Theme.media; onClicked: App.clearMedia() }
            ClearButton { objectName: "clearLiveVideo"; iconName: "livevideo"; text: qsTr("Clear Live Video"); layerActive: LiveVideo.live.length > 0; layerColor: Theme.media; onClicked: App.clearRequested("livevideo") }
        }

        // transport
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: root.transportLayer === "announcements" ? 88 : 64   // not by what plays: a loop would move the panels below
            color: Theme.panel
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 4
                spacing: 2
                RowLayout {
                    spacing: 2
                    Repeater {
                        model: [{ k: "media", t: qsTr("Presentation") }, { k: "announcements", t: qsTr("Announcements") }, { k: "audio", t: qsTr("Audio") }]
                        AbstractButton {
                            implicitHeight: 18; implicitWidth: tt.implicitWidth + 12
                            objectName: "transport-" + modelData.k
                            onClicked: root.transportLayer = modelData.k
                            background: Rectangle { color: root.transportLayer === modelData.k ? Theme.control : "transparent" }
                            contentItem: Text { id: tt; text: modelData.t; color: root.transportLayer === modelData.k ? Theme.text : Theme.textDim; font.pixelSize: Theme.tiny; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }
                    }
                    Item { Layout.fillWidth: true }
                    Text {   // Go To Next countdown (SPEC §3.1.4)
                        objectName: "autoAdvance"
                        visible: Actions.autoAdvanceRemaining >= 0
                        text: qsTr("Next in %1s").arg(Math.ceil(Actions.autoAdvanceRemaining))
                        color: Theme.live; font.pixelSize: Theme.tiny; font.family: Theme.font; font.features: Theme.digits
                        MouseArea { anchors.fill: parent; onClicked: Actions.cancelAutoAdvance(); ToolTip.visible: containsMouse; hoverEnabled: true; ToolTip.text: qsTr("Click to cancel auto-advance") }
                    }
                }
                RowLayout {   // announcements are slides: step through them
                    visible: root.transportLayer === "announcements"
                    spacing: 2
                    ToolButtonPP { objectName: "previousAnnouncement"; iconName: "chevron"; rotation: 90; showLabel: false; implicitWidth: 26; implicitHeight: 22; ToolTip.text: qsTr("Previous Announcement"); onClicked: Screens.previousAnnouncement() }
                    ToolButtonPP { objectName: "nextAnnouncement"; iconName: "chevron"; rotation: -90; showLabel: false; implicitWidth: 26; implicitHeight: 22; ToolTip.text: qsTr("Next Announcement"); onClicked: Screens.nextAnnouncement() }
                    Text { Layout.fillWidth: true; elide: Text.ElideRight; color: Theme.textDim; font.pixelSize: Theme.tiny
                           textFormat: Text.PlainText; text: Screens.announcementSlide >= 0 ? DocStore.name(Screens.announcementPath) : qsTr("No announcement live") }
                }
                RowLayout {
                    objectName: "transportRow"
                    visible: !announcements || MediaEngine.announcement.video === true
                    spacing: 2
                    readonly property bool audio: root.transportLayer === "audio"
                    readonly property bool announcements: root.transportLayer === "announcements"
                    readonly property bool playing: audio ? MediaEngine.audioPlaying : announcements ? MediaEngine.announcementPlaying : MediaEngine.playing
                    readonly property real position: audio ? MediaEngine.audioPosition : announcements ? MediaEngine.announcementPosition : MediaEngine.position
                    readonly property real duration: audio ? MediaEngine.audioDuration : announcements ? MediaEngine.announcementDuration : MediaEngine.duration
                    readonly property real end: position < 0 || duration <= 0 ? 0 : MediaEngine.endOf(root.transportLayer)   // read again as it plays: the out point can change
                    ToolButtonPP { iconName: "begin"; showLabel: false; implicitWidth: 26; implicitHeight: 22; onClicked: MediaEngine.seek(root.transportLayer, 0) }
                    ToolButtonPP { iconName: "back15"; showLabel: false; implicitWidth: 26; implicitHeight: 22; onClicked: MediaEngine.skip(root.transportLayer, -15000) }
                    ToolButtonPP { objectName: "playPause"; iconName: parent.playing ? "pause" : "play"; showLabel: false; implicitWidth: 26; implicitHeight: 22; onClicked: MediaEngine.togglePlay(root.transportLayer) }
                    ToolButtonPP { iconName: "fwd15"; showLabel: false; implicitWidth: 26; implicitHeight: 22; onClicked: MediaEngine.skip(root.transportLayer, 15000) }
                    ToolButtonPP {
                        objectName: "goToEnd"
                        iconName: "end"; showLabel: false; implicitWidth: 26; implicitHeight: 22
                        onClicked: MediaEngine.toEnd(root.transportLayer, root.endSeconds * 1000)
                        ToolTip.text: root.endSeconds ? qsTr("Go to %1 seconds before the end (right-click to change)").arg(root.endSeconds) : qsTr("Go to the end (right-click to change)")
                        MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: endMenu.popup() }
                        Menu {
                            id: endMenu
                            objectName: "goToEndMenu"
                            Repeater {
                                model: [0, 10, 30, 60, 90]
                                MenuItem { text: qsTr("-%1 seconds").arg(modelData); checkable: true; checked: root.endSeconds === modelData
                                           onTriggered: { root.endSeconds = modelData; Prefs.setValue("transport/secondsFromEnd", modelData); checked = Qt.binding(() => root.endSeconds === modelData) } }
                            }
                        }
                    }
                    Text { textFormat: Text.PlainText; text: root.fmt(parent.position); color: Theme.textDim; font.pixelSize: Theme.tiny; font.family: Theme.font; font.features: Theme.digits }
                    Slider {
                        objectName: "transportSlider"
                        Layout.fillWidth: true
                        implicitHeight: 16
                        from: 0; to: Math.max(1, parent.end)
                        value: parent.position
                        onMoved: MediaEngine.seek(root.transportLayer, value)
                    }
                    Text { objectName: "transportLeft"; textFormat: Text.PlainText; text: "-" + root.fmt(Math.max(0, parent.end - parent.position)); color: Theme.textDim; font.pixelSize: Theme.tiny; font.family: Theme.font; font.features: Theme.digits }
                }
            }
        }
        // Slide Destination = Stage (Ctrl+0): red indicator, click to revert (SPEC §1.6)
        AbstractButton {
            objectName: "stageOnlyIndicator"
            visible: Screens.stageOnly
            Layout.fillWidth: true; Layout.margins: 4
            implicitHeight: 22
            onClicked: Screens.stageOnly = false
            background: Rectangle { color: Theme.clearAll }
            contentItem: Text { text: qsTr("Stage Only"); color: "white"; font.bold: true; font.pixelSize: Theme.small; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
            ToolTip.visible: hovered; ToolTip.text: qsTr("Slides go to stage screens only. Click to show them on audience screens again (Ctrl+0).")
        }
    }
}
