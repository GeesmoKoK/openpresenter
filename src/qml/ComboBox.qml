import QtQuick
import QtQuick.Controls as C
import OpenPresenter

// Dark drop-down; shadows QtQuick.Controls' ComboBox in every file that imports OpenPresenter last.
C.ComboBox {
    id: c
    implicitHeight: 24
    font.pixelSize: Theme.small
    padding: 6   // the style takes it off the margins of the text, which would cut g, p and y
    leftPadding: 0; rightPadding: 20; topPadding: 0; bottomPadding: 0   // the text has a side margin of its own
    background: Rectangle {
        implicitWidth: 100
        color: c.down ? Theme.controlPressed : c.hovered ? Theme.controlHover : Theme.control
        border.color: Theme.select; border.width: c.visualFocus ? 1 : 0
    }
    delegate: C.ItemDelegate {
        id: row
        required property var model
        required property int index
        width: ListView.view ? ListView.view.width : 0
        highlighted: c.highlightedIndex === index
        contentItem: Text {
            text: c.textAt(row.index)
            textFormat: Text.PlainText   // names of devices, screens, timers… come from files or the system
            font.pixelSize: c.font.pixelSize; font.weight: c.currentIndex === row.index ? Font.DemiBold : Font.Normal
            color: row.highlighted ? c.palette.highlightedText : c.palette.text
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
    }
    indicator: Icon {
        x: c.width - width - 5; y: (c.height - height) / 2
        name: "chevron"; size: 11; color: c.enabled ? Theme.textDim : Theme.textDisabled
    }
}
