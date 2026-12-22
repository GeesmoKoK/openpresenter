import QtQuick
import QtQuick.Shapes

// Original line-icon set on a 24x24 grid, drawn with SVG path data.
Item {
    id: root
    property string name
    property color color: Theme.text
    property real size: 18
    property real stroke: 1.6
    property bool filled: false
    implicitWidth: size
    implicitHeight: size

    readonly property var paths: ({
        "search": "M10.5 4a6.5 6.5 0 1 1 0 13a6.5 6.5 0 1 1 0-13z M15.3 15.3L20 20",
        "text": "M3 18L8 5L13 18 M4.8 13.5h6.4 M15 12.5c.6-1.2 1.7-1.8 3-1.8c1.8 0 3 1 3 2.8V18 M21 15.2c-.9-.6-2-.8-3-.8c-1.6 0-3 .8-3 2c0 1.1.9 1.8 2.2 1.8c1.6 0 2.8-.9 3.8-2",
        "theme": "M12 3a9 9 0 1 0 0 18c1.2 0 1.8-.8 1.8-1.7c0-1.3-1.2-1.7-1.2-2.8c0-1 .8-1.7 1.9-1.7H17a4 4 0 0 0 4-4C21 6.6 17 3 12 3z M7.5 11.5h.01 M10 7.5h.01 M14.5 7.5h.01",
        "show": "M3 5h18v11H3z M8 20h8 M12 16v4",
        "edit": "M4 20h4L19 9l-4-4L4 16z M13.5 6.5l4 4",
        "reflow": "M4 6h16 M4 10h16 M4 14h10 M4 18h7 M17 14v6 M14.5 17.5L17 20l2.5-2.5",
        "bible": "M5 4h11a3 3 0 0 1 3 3v13H8a3 3 0 0 1-3-3z M5 17a3 3 0 0 1 3-3h11 M11 7v5 M9 9h4",
        "more": "M6 12h.01 M12 12h.01 M18 12h.01",
        "calendar": "M4 6h16v14H4z M4 10h16 M8 3v5 M16 3v5",
        "chevron": "M7 10l5 5l5-5",
        "content": "M4 7l8-4l8 4l-8 4z M4 12l8 4l8-4 M4 17l8 4l8-4",
        "media": "M3 5h18v14H3z M3 15l5-5l4 4l3-3l6 6 M15.5 8.5h.01",
        "looks": "M7 5.5a3 3 0 1 1 0 6a3 3 0 1 1 0-6z M17 5.5a3 3 0 1 1 0 6a3 3 0 1 1 0-6z M10 8.5q2-1.5 4 0 M4 8.5L2.5 7 M20 8.5L21.5 7 M12 15.5c-1.5-1.5-4-1.5-5.5 0c-1 1-2.5 1.2-3.5.5c1 2.5 4 3.5 6.5 2c1.2-.7 2-1.5 2.5-2.5c.5 1 1.3 1.8 2.5 2.5c2.5 1.5 5.5.5 6.5-2c-1 .7-2.5.5-3.5-.5c-1.5-1.5-4-1.5-5.5 0z",   // disguise: glasses over a moustache (own drawing)
        "bell": "M6 16V11a6 6 0 0 1 12 0v5l1.5 2h-15z M10 20.5a2 2 0 0 0 4 0",
        "live": "M12 9a3 3 0 1 1 0 6a3 3 0 1 1 0-6z M7.8 7.8a6 6 0 0 0 0 8.4 M16.2 7.8a6 6 0 0 1 0 8.4 M5 5a10 10 0 0 0 0 14 M19 5a10 10 0 0 1 0 14",
        "audience": "M2 5h20v12H2z M9 21h6 M12 17v4",
        "stage": "M4 4h16v10H4z M7 8h10 M7 11h6 M2 20h20 M8 14l-2 6 M16 14l2 6",
        "bell": "M6 16V11a6 6 0 0 1 12 0v5l2 2H4z M10 20a2 2 0 0 0 4 0",
        "user": "M12 4a4 4 0 1 1 0 8a4 4 0 1 1 0-8z M4 21c1-4 4-6 8-6s7 2 8 6",
        "x": "M6 6l12 12 M18 6L6 18",
        "audio": "M9 18V6l11-2v12 M9 18a3 3 0 1 1-3-3a3 3 0 0 1 3 3z M20 16a3 3 0 1 1-3-3a3 3 0 0 1 3 3z",
        "messages": "M4 5h16v10H9l-5 4z",
        "props": "M12 3l9 5l-9 5l-9-5z M3 13l9 5l9-5",
        "announcements": "M3 10v4h3l7 5V5L6 10z M17 9a4 4 0 0 1 0 6 M19.5 6.5a7.5 7.5 0 0 1 0 11",
        "slide": "M3 4h18v16H3z M8 8h8 M12 8v9",
        "livevideo": "M3 7h12v10H3z M15 10l6-3v10l-6-3z",
        "begin": "M6 5v14 M19 5L9 12l10 7z",
        "back15": "M12 5a7 7 0 1 1-7 7 M12 5H8 M12 5l-3-3 M12 5l-3 3",
        "play": "M7 4l13 8l-13 8z",
        "pause": "M7 4h3v16H7z M14 4h3v16h-3z",
        "fwd15": "M12 5a7 7 0 1 0 7 7 M12 5h4 M12 5l3-3 M12 5l3 3",
        "end": "M18 5v14 M5 5l10 7l-10 7z",
        "timers": "M12 7v5l3 2 M12 3a9 9 0 1 1 0 18a9 9 0 1 1 0-18z",
        "macros": "M4 4h16v16H4z M8 16V8l4 5l4-5v8",
        "plus": "M12 5v14 M5 12h14",
        "minus": "M5 12h14",
        "grid": "M4 4h7v7H4z M13 4h7v7h-7z M4 13h7v7H4z M13 13h7v7h-7z",
        "list": "M4 6h16 M4 10h16 M4 14h16 M4 18h16",
        "easy": "M5 5h14 M12 5v15",
        "dots": "M5 12h.01 M12 12h.01 M19 12h.01",
        "gear": "M12 9a3 3 0 1 1 0 6a3 3 0 1 1 0-6z M12 2v3 M12 19v3 M2 12h3 M19 12h3 M4.9 4.9l2.1 2.1 M17 17l2.1 2.1 M4.9 19.1L7 17 M17 7l2.1-2.1",
        "library": "M4 4h4v16H4z M10 4h4v16h-4z M16 5l3.5-.8L22 19l-3.5.8z",
        "playlist": "M4 6h11 M4 11h11 M4 16h7 M17 14v6 M14 17h6",
        "folder": "M3 6h6l2 2h10v11H3z",
        "doc": "M6 3h8l4 4v14H6z M14 3v4h4",
        "header": "M4 9h16v6H4z",
        "placeholder": "M4 8h3 M10 8h4 M17 8h3 M4 16h3 M10 16h4 M17 16h3 M4 8v8 M20 8v8",
        "transition": "M12 3l9 9l-9 9l-9-9z",
        "target": "M12 3a9 9 0 1 1 0 18a9 9 0 1 1 0-18z M12 8a4 4 0 1 1 0 8a4 4 0 1 1 0-8z M12 11.5a.5.5 0 1 1 0 1a.5.5 0 1 1 0-1z",
        "arrangement": "M3 7h5v10H3z M10 7h5v10h-5z M17 7h4v10h-4z",
        "timeline": "M3 12h18 M7 8v8 M12 6v12 M17 9v6",
        "warning": "M12 3l10 18H2z M12 10v5 M12 18h.01",
        "speaker": "M4 9v6h4l5 4V5L8 9z M16 9a4 4 0 0 1 0 6",
        "check": "M5 12l5 5L20 7",
        "lock": "M6 11h12v10H6z M8 11V8a4 4 0 0 1 8 0v3",
        "eye": "M12 5c-5 0-9 7-9 7s4 7 9 7s9-7 9-7s-4-7-9-7z M12 10a2 2 0 1 1 0 4a2 2 0 1 1 0-4z",
        "trash": "M4 7h16 M9 7V4h6v3 M6 7l1 13h10l1-13",
        "shape": "M4 4h9v9H4z M15 11a5 5 0 1 1 0 10a5 5 0 1 1 0-10z",
        "image": "M3 5h18v14H3z M3 15l5-5l4 4l3-3l6 6",
        "video": "M3 5h18v14H3z M10 9l5 3l-5 3z",
        "web": "M12 3a9 9 0 1 1 0 18a9 9 0 1 1 0-18z M3 12h18 M12 3c-3 3-3 15 0 18 M12 3c3 3 3 15 0 18",
        "ticker": "M3 8h18v8H3z M6 12h7 M16 10l2 2l-2 2",
        "link": "M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1 M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1",
        "sticker": "M5 4h14v9l-6 7H5z M13 20v-7h6",
        "undo": "M9 5L4 10l5 5 M4 10h10a5 5 0 0 1 0 10h-3",
        "redo": "M15 5l5 5l-5 5 M20 10H10a5 5 0 0 0 0 10h3",
        "alignLeft": "M4 3v18 M7 7h10v4H7z M7 14h6v4H7z",
        "alignHCenter": "M12 3v18 M6 7h12v4H6z M8 14h8v4H8z",
        "alignRight": "M20 3v18 M7 7h10v4H7z M11 14h6v4h-6z",
        "alignTop": "M3 4h18 M7 7h4v10H7z M14 7h4v6h-4z",
        "alignVCenter": "M3 12h18 M7 6h4v12H7z M14 8h4v8h-4z",
        "alignBottom": "M3 20h18 M7 7h4v10H7z M14 11h4v6h-4z",
        "distH": "M3 4v16 M21 4v16 M9 8h6v8H9z",
        "distV": "M4 3h16 M4 21h16 M8 9h8v6H8z",
        "front": "M8 8h12v12H8z M4 4h10v2 M4 4v10h2",
        "back": "M4 4h12v12H4z M18 8h2v12H8v-2",
        "ruler": "M3 8h18v8H3z M7 8v3 M11 8v4 M15 8v3 M19 8v4",
        "fit": "M4 9V4h5 M15 4h5v5 M20 15v5h-5 M9 20H4v-5"
    })

    Shape {
        anchors.centerIn: parent
        width: 24; height: 24
        scale: root.size / 24
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: root.color
            strokeWidth: root.stroke
            fillColor: root.filled ? root.color : "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.paths[root.name] || "" }
        }
    }
}
