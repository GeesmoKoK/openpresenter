import QtQuick
import QtQuick.Controls as C
import QtQuick.Controls.impl
import OpenPresenter

// Flat rectangular button; shadows QtQuick.Controls' Button in every file that imports OpenPresenter last.
C.Button {
    id: b
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: 26
    leftPadding: 12; rightPadding: 12; topPadding: 0; bottomPadding: 0
    contentItem: IconLabel {
        spacing: b.spacing; mirrored: b.mirrored; display: b.display; icon: b.icon
        text: b.text; font: b.font
        color: !b.enabled ? Theme.textDisabled : b.highlighted ? Theme.selectInk : Theme.text
    }
    background: Rectangle {
        implicitWidth: 40; implicitHeight: 26
        color: b.highlighted && b.enabled ? (b.down ? Qt.darker(Theme.select, 1.2) : Theme.select)
             : b.down || b.checked ? Theme.controlPressed : b.hovered && b.enabled ? Theme.controlHover : Theme.control
        opacity: b.enabled ? 1 : 0.5
        border.color: Theme.select; border.width: b.visualFocus ? 1 : 0
    }
}
