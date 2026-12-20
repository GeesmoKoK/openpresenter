import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Ambon

// Right column top: Preview, screen picker, Clear row, Transport (SPEC §1.6).
Rectangle {
    id: root
    color: Theme.panel
    property string transportLayer: "media"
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
        hoverEnabled: true
        background: Rectangle { radius: 4; color: cb.down ? Theme.controlPressed : cb.hovered ? Theme.controlHover : Theme.control }
        contentItem: Item {
            Icon { anchors.centerIn: parent; name: cb.iconName; size: 16; color: cb.layerActive ? Theme.iconActive : Theme.iconIdle }
            Rectangle { visible: cb.layerActive; anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter; width: 14; height: 2; radius: 1; color: cb.layerColor }
        }
        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: text
    }

    ColumnLayout {
        id: col
        anchors.fill: parent
        spacing: 0

        LayerStack {
            objectName: "preview"
            Layout.fillWidth: true
            Layout.preferredHeight: width * 9 / 16
        }
        ComboBox {
            Layout.fillWidth: true; Layout.margins: 4
            implicitHeight: 24
            font.pixelSize: Theme.small
            model: [qsTr("Audience")].concat(Qt.application.screens.length > 1 ? [qsTr("Stage")] : [])
        }

        // clear row
        RowLayout {
            Layout.fillWidth: true; Layout.margins: 4
            spacing: 3
            AbstractButton {
                id: clearAllBtn
                objectName: "clearAll"
                Layout.fillWidth: true
                implicitHeight: 30
                hoverEnabled: true
                onClicked: App.clearAll()
                background: Rectangle { radius: 4; color: clearAllBtn.down ? Qt.darker(Theme.clearAll, 1.3) : clearAllBtn.hovered ? Qt.lighter(Theme.clearAll, 1.1) : Theme.clearAll }
                contentItem: Row {
                    spacing: 4
                    leftPadding: 6
                    Icon { name: "x"; size: 14; color: "white"; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Clear All"); color: "white"; font.pixelSize: Theme.small; font.bold: true; anchors.verticalCenter: parent.verticalCenter }
                }
                ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Clear All (F1)")
            }
            ClearButton { objectName: "clearAudio"; iconName: "audio"; text: qsTr("Clear Audio (F5)"); layerActive: App.audioSource.length > 0; onClicked: App.clearAudio() }
            ClearButton { objectName: "clearMessages"; iconName: "messages"; text: qsTr("Clear Messages (F6)"); onClicked: App.clearRequested("messages") }
            ClearButton { objectName: "clearProps"; iconName: "props"; text: qsTr("Clear Props (F4)"); onClicked: App.clearRequested("props") }
            ClearButton { objectName: "clearAnnouncements"; iconName: "announcements"; text: qsTr("Clear Announcements (F7)"); layerColor: Theme.announce; onClicked: App.clearRequested("announcements") }
            ClearButton { objectName: "clearSlide"; iconName: "slide"; text: qsTr("Clear Slide (F2)"); layerActive: App.slideLayer; onClicked: App.clearSlide() }
            ClearButton { objectName: "clearMedia"; iconName: "media"; text: qsTr("Clear Media (F3)"); layerActive: App.mediaSource.length > 0; layerColor: Theme.media; onClicked: App.clearMedia() }
            ClearButton { objectName: "clearLiveVideo"; iconName: "livevideo"; text: qsTr("Clear Live Video"); onClicked: App.clearRequested("livevideo") }
        }

        // transport
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            color: Theme.panelAlt
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 4
                spacing: 2
                RowLayout {
                    spacing: 2
                    Repeater {
                        model: [{ k: "media", t: qsTr("Presentation") }, { k: "announcements", t: qsTr("Announcements") }, { k: "audio", t: qsTr("Audio") }]
                        AbstractButton {
                            implicitHeight: 18; implicitWidth: tt.implicitWidth + 12
                            onClicked: root.transportLayer = modelData.k
                            background: Rectangle { radius: 3; color: root.transportLayer === modelData.k ? Theme.controlPressed : "transparent" }
                            contentItem: Text { id: tt; text: modelData.t; color: Theme.textDim; font.pixelSize: Theme.tiny; horizontalAlignment: Text.AlignHCenter }
                        }
                    }
                }
                RowLayout {
                    spacing: 2
                    readonly property bool audio: root.transportLayer === "audio"
                    ToolButtonPP { iconName: "begin"; showLabel: false; implicitWidth: 26; implicitHeight: 22; onClicked: MediaEngine.seek(root.transportLayer, 0) }
                    ToolButtonPP { iconName: "back15"; showLabel: false; implicitWidth: 26; implicitHeight: 22; onClicked: MediaEngine.skip(root.transportLayer, -15000) }
                    ToolButtonPP { objectName: "playPause"; iconName: (parent.audio ? MediaEngine.audioPlaying : MediaEngine.playing) ? "pause" : "play"; showLabel: false; implicitWidth: 26; implicitHeight: 22; onClicked: MediaEngine.togglePlay(root.transportLayer) }
                    ToolButtonPP { iconName: "fwd15"; showLabel: false; implicitWidth: 26; implicitHeight: 22; onClicked: MediaEngine.skip(root.transportLayer, 15000) }
                    ToolButtonPP { iconName: "end"; showLabel: false; implicitWidth: 26; implicitHeight: 22; onClicked: MediaEngine.toEnd(root.transportLayer, 0) }
                    Text { text: root.fmt(parent.audio ? MediaEngine.audioPosition : MediaEngine.position); color: Theme.textDim; font.pixelSize: Theme.tiny; font.family: "monospace" }
                    Slider {
                        Layout.fillWidth: true
                        implicitHeight: 16
                        from: 0; to: Math.max(1, parent.audio ? MediaEngine.audioDuration : MediaEngine.duration)
                        value: parent.audio ? MediaEngine.audioPosition : MediaEngine.position
                        onMoved: MediaEngine.seek(root.transportLayer, value)
                    }
                    Text { text: "-" + root.fmt((parent.audio ? MediaEngine.audioDuration - MediaEngine.audioPosition : MediaEngine.duration - MediaEngine.position)); color: Theme.textDim; font.pixelSize: Theme.tiny; font.family: "monospace" }
                }
            }
        }
    }
}
