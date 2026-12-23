import QtQuick
import QtQuick.Controls as C
import OpenPresenter

// Flat number box; shadows QtQuick.Controls' SpinBox in every file that imports OpenPresenter last.
C.SpinBox {
    id: s
    implicitHeight: 26; implicitWidth: 110
    padding: 0; leftPadding: 24; rightPadding: 24
    background: Rectangle { color: Theme.field; border.color: s.activeFocus ? Theme.select : "transparent" }
    down.indicator: Rectangle { width: 22; height: s.height; color: s.down.pressed ? Theme.controlPressed : s.down.hovered ? Theme.controlHover : "transparent"
                                Icon { anchors.centerIn: parent; name: "minus"; size: 10; color: Theme.textDim } }
    up.indicator: Rectangle { x: s.width - width; width: 22; height: s.height; color: s.up.pressed ? Theme.controlPressed : s.up.hovered ? Theme.controlHover : "transparent"
                              Icon { anchors.centerIn: parent; name: "plus"; size: 10; color: Theme.textDim } }
}
