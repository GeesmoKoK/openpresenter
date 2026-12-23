pragma Singleton
import QtQuick

// Look of the program (docs/SPEC.md §1.9): graphite sheets on a darker ground, right angles, no gradients or shadows.
// Platinum marks what is chosen, orange only what is on the screens. Tune here only.
QtObject {
    readonly property color window: "#101010"          // the ground between the sheets
    readonly property color panel: "#1D1D1D"           // a sheet
    readonly property color panelAlt: "#232323"
    readonly property color toolbar: "#1D1D1D"
    readonly property color control: "#363636"
    readonly property color controlHover: "#424242"
    readonly property color controlPressed: "#4E4E4E"
    readonly property color field: "#2A2A2A"           // where one writes
    readonly property color separator: "#2D2D2D"
    readonly property color highlight: "#333333"
    readonly property color text: "#EFEFEE"
    readonly property color textDim: "#A6A6A4"
    readonly property color textDisabled: "#6D6D6B"
    readonly property color live: "#F2A541"
    readonly property color media: "#B79BE0"
    readonly property color announce: "#6CC08B"
    readonly property color select: "#DCDAD5"          // platinum; what is written on it is selectInk
    readonly property color selectInk: "#151515"
    readonly property color picked: "#3A3A3A"          // the open row of a list that is not the main one
    readonly property color canvas: "#4FB8A5"          // handles and guides on a slide, which may be of any colour
    readonly property color clearAll: "#D9534F"
    readonly property color on: "#5FBF7F"
    readonly property color warn: "#F0C94A"
    readonly property color err: "#FF7A68"
    readonly property color iconIdle: "#6D6D6B"
    readonly property color iconActive: "#EFEFEE"

    readonly property string font: Application.font.family   // Hanken Grotesk, see Prefs::useInterfaceFont
    readonly property int body: 12
    readonly property int small: 11
    readonly property int tiny: 10
    readonly property int rowHeight: 24
    readonly property int toolbarHeight: 52
    readonly property int headerHeight: 34
    readonly property int footerHeight: 34
    readonly property int gutter: 8        // between the sheets
    // Ink on a colour that comes from a file
    readonly property var digits: ({ "tnum": 1 })   // figures of one width, for what counts
    function ink(c) { return c.r * 0.299 + c.g * 0.587 + c.b * 0.114 > 0.6 ? selectInk : "#FFFFFF" }

    // Names in buttons, check boxes and dialog titles, whose style has no textFormat to set: an invisible word joiner
    // after "<" and "&" keeps them from being taken for HTML. In a Button also double the "&" (it marks a mnemonic).
    function plain(s) { return String(s).replace(/[<&]/g, "$&\u2060") }
}
