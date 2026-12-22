import QtQuick
import OpenPresenter

// Glyph for a macro / clear-group image type name ("LetterA", "Seven", "Audio", "XClear", "All", ...).
Item {
    id: root
    property string kind
    property color color: Theme.text
    property real size: 18
    implicitWidth: size; implicitHeight: size
    readonly property var digits: ({ Zero: "0", One: "1", Two: "2", Three: "3", Four: "4", Five: "5", Six: "6", Seven: "7", Eight: "8", Nine: "9" })
    readonly property var icons: ({ Audio: "audio", Bell: "bell", Message: "messages", Play: "play", Slide: "slide", Target: "target", Timer: "timers",
                                    VideoInput: "livevideo", XClear: "x", All: "x", Arrow: "chevron", Megaphone: "announcements", Megahorn: "announcements",
                                    Star: "transition", Sun: "theme", Default: "macros", Custom: "image", Glasses: "eye", Eyeglasses: "eye", Sunglasses: "looks" })
    readonly property string text: kind.startsWith("Letter") ? kind.slice(6) : (digits[kind] || (icons[kind] ? "" : kind.slice(0, 1)))
    Icon { anchors.centerIn: parent; visible: root.text === ""; name: root.icons[root.kind] || ""; size: root.size; color: root.color }
    Text { anchors.centerIn: parent; visible: root.text !== ""; textFormat: Text.PlainText; text: root.text; color: root.color; font.pixelSize: root.size * 0.9; font.bold: true }
}
