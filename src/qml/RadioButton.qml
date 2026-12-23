import QtQuick
import QtQuick.Controls as C
import OpenPresenter

// Small radio button; shadows QtQuick.Controls' RadioButton in every file that imports OpenPresenter last.
C.RadioButton {
    id: c
    padding: 4
    spacing: 7
    topPadding: 0; bottomPadding: 0
    implicitHeight: 24
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    indicator: Rectangle {
        x: c.leftPadding; anchors.verticalCenter: parent.verticalCenter
        width: 14; height: 14; radius: 7
        color: "transparent"
        border.color: c.visualFocus || c.checked ? Theme.select : Theme.textDisabled
        Rectangle { anchors.centerIn: parent; visible: c.checked; width: 6; height: 6; radius: 3; color: Theme.select }
    }
    contentItem: Text {
        leftPadding: 14 + (c.text ? c.spacing : 0)
        textFormat: Text.PlainText; text: c.text; font: c.font; color: c.enabled ? Theme.text : Theme.textDisabled
        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
    }
}
