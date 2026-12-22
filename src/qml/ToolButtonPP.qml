import QtQuick
import QtQuick.Controls

// Toolbar button: icon above a small label (SPEC §1.2).
AbstractButton {
    id: b
    property string iconName: ""
    property bool active: false
    property color tint: Theme.text
    property bool showLabel: true
    implicitWidth: Math.max(46, lbl.implicitWidth + 12)
    implicitHeight: showLabel ? Theme.toolbarHeight - 6 : 26
    hoverEnabled: true
    background: Rectangle {
        radius: Theme.radius
        color: b.down ? Theme.controlPressed : b.active ? Theme.control : b.hovered ? Theme.controlHover : "transparent"
    }
    contentItem: Column {
        spacing: 2
        topPadding: b.showLabel ? 4 : Math.max(0, (b.availableHeight - 20) / 2)
        Icon { name: b.iconName; size: 20; color: b.enabled ? b.tint : Theme.textDisabled; anchors.horizontalCenter: parent.horizontalCenter }
        Text {
            id: lbl
            visible: b.showLabel
            textFormat: Text.PlainText; text: b.text
            color: b.enabled ? (b.active ? Theme.text : Theme.textDim) : Theme.textDisabled
            font.family: Theme.font; font.pixelSize: Theme.tiny
            anchors.horizontalCenter: parent.horizontalCenter
        }
    }
    ToolTip.visible: hovered && ToolTip.text.length > 0
    ToolTip.delay: 600
}
