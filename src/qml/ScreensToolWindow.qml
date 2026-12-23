import QtQuick
import QtQuick.Controls

// Base for the output-system tool windows (Screens, Looks, Stage Editor, Test Patterns...): dark theme.
ApplicationWindow {
    color: Theme.panel
    font.family: Theme.font
    font.pixelSize: Theme.body
    palette.window: Theme.panel
    palette.windowText: Theme.text
    palette.base: Theme.field
    palette.alternateBase: Theme.panelAlt
    palette.text: Theme.text
    palette.button: Theme.control
    palette.buttonText: Theme.text
    palette.highlight: Theme.select
    palette.highlightedText: Theme.selectInk
    palette.mid: Theme.controlHover
    palette.light: Theme.controlHover
    palette.midlight: Theme.controlHover
    palette.dark: Theme.separator
    palette.placeholderText: Theme.textDisabled
    palette.toolTipBase: Theme.control
    palette.toolTipText: Theme.text
}
