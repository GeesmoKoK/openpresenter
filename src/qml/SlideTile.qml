import QtQuick
import Ambon

// One slide thumbnail with its label bar (SPEC §1.5 "Slide thumbnail anatomy").
Item {
    id: tile
    property string path
    property int cue: -1
    property int number: 0
    property string group
    property color groupColor: "#555"
    property string label
    property color labelColor: "transparent"
    property string hotKey
    property bool live: false
    property bool selected: false
    property bool enabled: true
    signal clicked(var mouse)
    signal doubleClicked()

    readonly property color barColor: label.length && labelColor.a > 0 ? labelColor : groupColor
    opacity: enabled ? 1 : 0.4

    Rectangle {
        id: frame
        anchors.fill: parent
        radius: 3
        color: "black"
        border.width: tile.live ? 3 : tile.selected ? 2 : 0
        border.color: tile.live ? Theme.live : Theme.select
        clip: true

        SlideView {
            id: view
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: frame.border.width }
            height: width * 9 / 16
            path: tile.path
            cue: tile.cue
        }
        Rectangle {
            id: barRect
            anchors { left: parent.left; right: parent.right; top: view.bottom; bottom: parent.bottom; margins: frame.border.width; topMargin: 0 }
            color: tile.barColor
            readonly property color ink: (barRect.color.r * 0.299 + barRect.color.g * 0.587 + barRect.color.b * 0.114) > 0.6 ? "black" : "white"
            Text {
                anchors.verticalCenter: parent.verticalCenter
                x: 5
                text: tile.number + "  " + (tile.label.length ? tile.label : tile.group)
                color: barRect.ink
                font.family: Theme.font; font.pixelSize: Theme.small; font.bold: true
                elide: Text.ElideRight
                width: parent.width - 10
            }
        }
        Rectangle {
            visible: tile.hotKey.length > 0
            anchors { right: parent.right; top: parent.top; margins: 4 }
            width: 16; height: 16; radius: 3
            color: "#CC000000"
            Text { anchors.centerIn: parent; text: tile.hotKey; color: "white"; font.pixelSize: 10; font.bold: true }
        }
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (m) => tile.clicked(m)
        onDoubleClicked: tile.doubleClicked()
    }
}
