import QtQuick
import QtQuick.Layouts
import Ambon

// Default stage layout: current slide, next slide, clock, stage message (SPEC §4.10).
Rectangle {
    id: root
    color: "black"
    property date now: new Date()
    Timer { interval: 500; running: root.visible; repeat: true; onTriggered: root.now = new Date() }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: parent.height * 0.03
        spacing: parent.height * 0.02
        RowLayout {
            Layout.fillWidth: true
            Text { text: qsTr("Current Slide"); color: "#888"; font.pixelSize: root.height * 0.03 }
            Item { Layout.fillWidth: true }
            Text { text: Qt.formatTime(root.now, "hh:mm:ss"); color: "white"; font.pixelSize: root.height * 0.06; font.bold: true }
        }
        SlideView {
            Layout.fillWidth: true; Layout.preferredHeight: width * 9 / 16
            Layout.maximumHeight: root.height * 0.5
            path: App.livePath; cue: App.liveCue
            textOnly: true; textColor: "white"
        }
        Text { text: qsTr("Next Slide"); color: "#888"; font.pixelSize: root.height * 0.03 }
        SlideView {
            Layout.fillWidth: true; Layout.fillHeight: true
            path: App.livePath; cue: App.nextCue
            textOnly: true; textColor: "#d0d0d0"
        }
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: msg.implicitHeight + 20
            visible: App.stageMessage.length > 0
            color: "#B00020"
            Text { id: msg; anchors.centerIn: parent; width: parent.width - 20; text: App.stageMessage; color: "white"; font.pixelSize: root.height * 0.05; font.bold: true; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter }
        }
    }
}
