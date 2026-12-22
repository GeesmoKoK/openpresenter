import QtQuick
import OpenPresenter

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
    property var actions: []        // action types, drawn as icons on the label bar
    property real advance: 0        // Go To Next seconds
    property bool easy: false       // Easy view: the text large instead of the rendered slide
    property string text
    property int easySize: 18
    property string easyFont: Theme.font      // Easy view text options ("…" menu)
    property color easyColor: Theme.text
    property bool easyBold: false
    property bool easyItalic: false
    property int easyAlign: 1                 // 0 left, 1 centre, 2 right
    property string easyTruncate: "end"       // start | middle | end
    property bool showActions: true
    readonly property var glyphs: ({ media: "image", audio: "audio", videoInput: "livevideo", macro: "macros", timer: "timers", clear: "x", clearGroup: "x",
        prop: "props", message: "messages", stageLayout: "stage", slideDestination: "stage", look: "eye", mask: "shape", communication: "link",
        capture: "live", transport: "play", presentation: "doc", libraryPlaylist: "playlist", audioBinPlaylist: "playlist", mediaBinPlaylist: "playlist" })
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
            anchors.fill: view
            visible: tile.easy
            color: Theme.panelAlt
            Text {
                anchors.fill: parent; anchors.margins: 6
                text: tile.easyTruncate === "end" ? tile.text : tile.text.replace(/\s*\n\s*/g, " / ")
                textFormat: Text.PlainText
                color: tile.easyColor; font.family: tile.easyFont; font.pixelSize: tile.easySize; font.bold: tile.easyBold; font.italic: tile.easyItalic
                wrapMode: tile.easyTruncate === "end" ? Text.Wrap : Text.NoWrap
                elide: ({ start: Text.ElideLeft, middle: Text.ElideMiddle, end: Text.ElideRight })[tile.easyTruncate] ?? Text.ElideRight
                horizontalAlignment: [Text.AlignLeft, Text.AlignHCenter, Text.AlignRight][tile.easyAlign] ?? Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            }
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
                textFormat: Text.PlainText
                color: barRect.ink
                font.family: Theme.font; font.pixelSize: Theme.small; font.bold: true
                elide: Text.ElideRight
                width: icons.x - 8
            }
            Row {
                id: icons
                anchors { right: parent.right; rightMargin: 5; verticalCenter: parent.verticalCenter }
                spacing: 3
                Repeater { model: tile.showActions ? tile.actions : []; Icon { name: tile.glyphs[modelData] || "dots"; size: 12; color: barRect.ink } }
                Text { visible: tile.advance > 0; text: "⏱" + Math.round(tile.advance * 10) / 10; color: barRect.ink; font.pixelSize: Theme.tiny }
            }
        }
        Rectangle { visible: tile.selected && tile.live; anchors.fill: view; color: "transparent"; border.width: 2; border.color: Theme.select }   // selected and on air
        Rectangle {
            visible: tile.hotKey.length > 0
            anchors { right: parent.right; top: parent.top; margins: 4 }
            width: Math.max(16, hk.implicitWidth + 6); height: 16; radius: 3
            color: "#CC000000"
            Text { id: hk; anchors.centerIn: parent; text: tile.hotKey; color: "white"; font.pixelSize: 10; font.bold: true }
        }
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (m) => tile.clicked(m)
        onDoubleClicked: (m) => { if (m.button === Qt.LeftButton && !(m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) tile.doubleClicked() }
    }
}
