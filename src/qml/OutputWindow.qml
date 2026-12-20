import QtQuick
import QtQuick.Window
import Ambon

// A fullscreen audience or stage output on one physical screen (SPEC §4.1).
Window {
    id: w
    property var targetScreen
    property string kind: "audience"   // "audience" | "stage"
    property bool windowed: false
    screen: targetScreen
    x: targetScreen ? targetScreen.virtualX : 100
    y: targetScreen ? targetScreen.virtualY : 100
    width: windowed ? 960 : (targetScreen ? targetScreen.width : 960)
    height: windowed ? 540 : (targetScreen ? targetScreen.height : 540)
    flags: windowed ? Qt.Window : (Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint)
    visibility: windowed ? Window.Windowed : Window.FullScreen
    color: "black"
    title: kind === "audience" ? qsTr("Audience") : qsTr("Stage")

    LayerStack {
        visible: w.kind === "audience"
        anchors.centerIn: parent
        width: Math.min(parent.width, parent.height * 16 / 9)
        height: width * 9 / 16
    }
    StageDisplay { anchors.fill: parent; visible: w.kind === "stage" }
}
