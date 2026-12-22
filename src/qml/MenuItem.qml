import QtQuick
import QtQuick.Controls as C
import OpenPresenter

// Compact dark menu row (~24 px, like a native menu); shadows QtQuick.Controls' MenuItem in every file that imports OpenPresenter last.
C.MenuItem {
    id: m
    property color swatch: "transparent"   // group/label colour chip in the check column
    implicitWidth: Math.max(180, label.implicitWidth + leftPadding + rightPadding)
    implicitHeight: 24
    leftPadding: 24; rightPadding: m.subMenu ? 24 : 14
    topPadding: 0; bottomPadding: 0
    font.pixelSize: Theme.body
    // "&&" is a literal ampersand, a single "&" marks a mnemonic, which these menus do not underline
    readonly property string plainText: m.text.replace(/&&/g, "\u0001").replace(/&/g, "").replace(/\u0001/g, "&")
    contentItem: Text {
        id: label
        text: m.plainText
        textFormat: Text.PlainText   // names of groups, themes… come from files
        font: m.font
        color: !m.enabled ? Theme.textDisabled : m.highlighted ? "white" : Theme.text
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Item {
        width: 24; height: m.height
        Icon { anchors.centerIn: parent; visible: m.checkable && m.checked; name: "check"; size: 13; stroke: 2; color: label.color }
        Rectangle { anchors.centerIn: parent; visible: !m.checkable && m.swatch.a > 0; width: 10; height: 10; radius: 2; color: m.swatch }
    }
    arrow: Icon {
        x: m.width - width - 6; y: (m.height - height) / 2
        visible: m.subMenu; name: "chevron"; rotation: -90; size: 12; color: label.color
    }
    background: Rectangle {
        implicitHeight: 24
        x: 4; width: m.width - 8
        radius: 4
        color: m.highlighted && m.enabled ? Theme.select : "transparent"
    }
}
