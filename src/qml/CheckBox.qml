import QtQuick
import QtQuick.Controls as C
import OpenPresenter

// Small square check box; shadows QtQuick.Controls' CheckBox in every file that imports OpenPresenter last.
C.CheckBox {
    id: c
    padding: 4
    spacing: 7
    topPadding: 0; bottomPadding: 0
    implicitHeight: 24
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    indicator: Rectangle {
        x: c.leftPadding; anchors.verticalCenter: parent.verticalCenter
        width: 14; height: 14
        color: c.checked && c.enabled ? Theme.select : "transparent"
        border.color: c.visualFocus ? Theme.text : c.checked && c.enabled ? Theme.select : Theme.textDisabled
        Icon { anchors.centerIn: parent; visible: c.checked; name: "check"; size: 11; stroke: 3; color: c.enabled ? Theme.selectInk : Theme.textDisabled }
    }
    contentItem: Text {
        leftPadding: 14 + (c.text ? c.spacing : 0)
        textFormat: Text.PlainText; text: c.text; font: c.font; color: c.enabled ? Theme.text : Theme.textDisabled
        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
    }
}
