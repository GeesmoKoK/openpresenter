import QtQuick
import QtQuick.Controls as C
import OpenPresenter

// Dark drop-down; shadows QtQuick.Controls' ComboBox in every file that imports OpenPresenter last.
C.ComboBox {
    id: c
    implicitHeight: 24
    font.pixelSize: Theme.small
    leftPadding: 8; rightPadding: 20; topPadding: 0; bottomPadding: 0
    background: Rectangle {
        implicitWidth: 100
        radius: 4
        color: c.down ? Theme.controlPressed : c.hovered ? Theme.controlHover : Theme.control
        border.color: Theme.select; border.width: c.visualFocus ? 1 : 0
    }
    indicator: Icon {
        x: c.width - width - 5; y: (c.height - height) / 2
        name: "chevron"; size: 11; color: c.enabled ? Theme.textDim : Theme.textDisabled
    }
}
