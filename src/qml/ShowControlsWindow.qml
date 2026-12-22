import QtQuick
import QtQuick.Controls
import OpenPresenter

// Dark tool window: plain Window does not inherit the main window's palette or font.
ApplicationWindow {
    color: Theme.panel
    font.family: Theme.font
    font.pixelSize: Theme.body
    palette { window: Theme.panel; windowText: Theme.text; base: Theme.control; text: Theme.text; button: Theme.control; buttonText: Theme.text
              highlight: Theme.select; highlightedText: "white"; mid: Theme.controlHover; light: Theme.controlHover; dark: Theme.separator; placeholderText: Theme.textDisabled }
}
