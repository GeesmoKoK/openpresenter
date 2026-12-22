pragma Singleton
import QtQuick

// Dark theme tokens (docs/SPEC.md §1.9). Tune here only.
QtObject {
    readonly property color window: "#1B1B1C"
    readonly property color panel: "#232325"
    readonly property color panelAlt: "#2A2A2D"
    readonly property color toolbar: "#2E2E30"
    readonly property color control: "#3A3A3D"
    readonly property color controlHover: "#45454A"
    readonly property color controlPressed: "#505055"
    readonly property color separator: "#111112"
    readonly property color highlight: "#3C3C40"
    readonly property color text: "#E8E8EA"
    readonly property color textDim: "#A0A0A6"
    readonly property color textDisabled: "#66666B"
    readonly property color live: "#F5A623"
    readonly property color media: "#9B6BDF"
    readonly property color announce: "#3CC46A"
    readonly property color select: "#3D8EF7"
    readonly property color clearAll: "#E5484D"
    readonly property color on: "#34C759"
    readonly property color warn: "#FFCC00"
    readonly property color err: "#FF3B30"
    readonly property color iconIdle: "#6E6E6E"
    readonly property color iconActive: "#F2F2F2"

    readonly property string font: Qt.platform.os === "osx" ? "SF Pro Text" : Qt.platform.os === "windows" ? "Segoe UI Variable" : "Noto Sans"
    readonly property int body: 12
    readonly property int small: 11
    readonly property int tiny: 10
    readonly property int rowHeight: 22
    readonly property int toolbarHeight: 52
    readonly property int headerHeight: 34
    readonly property int footerHeight: 30
    readonly property int radius: 5

    // Names in buttons, check boxes and dialog titles, whose style has no textFormat to set: an invisible word joiner
    // after "<" and "&" keeps them from being taken for HTML. In a Button also double the "&" (it marks a mnemonic).
    function plain(s) { return String(s).replace(/[<&]/g, "$&\u2060") }
}
