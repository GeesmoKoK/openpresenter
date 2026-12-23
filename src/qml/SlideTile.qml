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
    property bool announced: false  // on air in the announcements layer
    readonly property bool onAir: live || announced
    readonly property color airColor: live ? Theme.live : Theme.announce
    property int inset: 0           // room at the sides for the outline, in a list that clips it
    property bool selected: false
    property bool enabled: true
    property var actions: []        // icons on the label bar: {type}, and for a macro its own {color, kind}
    property var media: ({})        // picture or video of the slide, see SlideThumb
    property var missing: []        // files that are not there, see MissingBadge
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
    readonly property var glyphs: ({ transition: "transition", media: "image", audio: "audio", videoInput: "livevideo", macro: "macros", timer: "timers", clear: "x", clearGroup: "x",
        prop: "props", message: "messages", stageLayout: "stage", slideDestination: "stage", look: "eye", mask: "shape", communication: "link",
        capture: "live", transport: "play", presentation: "doc", libraryPlaylist: "playlist", audioBinPlaylist: "playlist", mediaBinPlaylist: "playlist" })
    signal clicked(var mouse)
    signal doubleClicked()

    readonly property color barColor: label.length && labelColor.a > 0 ? labelColor : groupColor
    opacity: enabled ? 1 : 0.4

    Rectangle {
        id: frame
        anchors { fill: parent; leftMargin: tile.inset; rightMargin: tile.inset }
        color: "transparent"

        Rectangle { anchors.fill: view; color: "black" }
        SlideThumb {
            id: view
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: width * 9 / 16
            path: tile.path
            cue: tile.cue
            media: tile.media
        }
        Rectangle {
            anchors.fill: view
            visible: tile.easy && (tile.text !== "" || !view.hasMedia)   // a media slide has no text to show large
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
        Rectangle {   // on air, or chosen: around the picture, which keeps its size
            anchors { fill: view; margins: -border.width }
            visible: tile.onAir || tile.selected
            color: "transparent"
            border.width: tile.onAir ? 3 : 2
            border.color: tile.onAir ? tile.airColor : Theme.select
        }
        Item {
            id: barRect
            anchors { left: parent.left; right: parent.right; top: view.bottom; topMargin: 3; bottom: parent.bottom }
            readonly property color ink: tile.onAir ? tile.airColor : Theme.text
            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 4; height: 12; color: tile.barColor }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                x: 10
                text: tile.number + "  " + (tile.label.length ? tile.label : tile.group)
                textFormat: Text.PlainText
                color: barRect.ink
                font.family: Theme.font; font.pixelSize: Theme.small; font.weight: tile.onAir ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
                width: icons.x - 13
            }
            Row {
                id: icons
                anchors { right: parent.right; rightMargin: 5; verticalCenter: parent.verticalCenter }
                spacing: 3
                Repeater {
                    model: tile.showActions ? tile.actions : []
                    Loader {
                        id: icon
                        required property var modelData
                        anchors.verticalCenter: parent.verticalCenter
                        sourceComponent: modelData.kind ? macroIcon : plainIcon
                        Component { id: plainIcon; Icon { name: tile.glyphs[icon.modelData.type] || "dots"; size: 12; color: barRect.ink } }
                        Component {
                            id: macroIcon
                            Rectangle {   // the macro's colour may be any, also that of the bar: black or white behind it, whichever contrasts more
                                objectName: "macroIcon"
                                readonly property color tint: icon.modelData.color
                                function lin(c) { return c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4) }
                                implicitWidth: 15; implicitHeight: 15;
                                color: 0.2126 * lin(tint.r) + 0.7152 * lin(tint.g) + 0.0722 * lin(tint.b) > 0.179 ? "black" : "white"
                                MacrosGlyph { anchors.centerIn: parent; size: 12; kind: icon.modelData.kind; color: parent.tint }
                            }
                        }
                    }
                }
                Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter; visible: tile.advance > 0; text: "⏱" + Math.round(tile.advance * 10) / 10; color: barRect.ink; font.pixelSize: Theme.tiny }
            }
        }
        Rectangle { visible: tile.selected && tile.onAir; anchors.fill: view; color: "transparent"; border.width: 2; border.color: Theme.select }   // selected and on air
        MissingBadge { missing: tile.missing; anchors { left: parent.left; top: parent.top; margins: 4 } }
        Rectangle {
            visible: tile.hotKey.length > 0
            anchors { right: parent.right; top: parent.top; margins: 4 }
            width: Math.max(16, hk.implicitWidth + 6); height: 16;
            color: "#CC000000"
            Text { textFormat: Text.PlainText; id: hk; anchors.centerIn: parent; text: tile.hotKey; color: "white"; font.pixelSize: 10; font.bold: true }
        }
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (m) => tile.clicked(m)
        onDoubleClicked: (m) => { if (m.button === Qt.LeftButton && !(m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) tile.doubleClicked() }
    }
}
