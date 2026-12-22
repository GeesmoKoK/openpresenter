import QtQuick
import QtQuick.Controls
import OpenPresenter

// Compact seconds editor (value in tenths, arrows / wheel / typing).
SpinBox {
    id: s
    from: 0; to: 50
    editable: true; wheelEnabled: true
    implicitHeight: 22; implicitWidth: 78
    font.pixelSize: Theme.small
    padding: 0; leftPadding: 18; rightPadding: 18
    textFromValue: (v) => (v / 10).toFixed(1) + "s"
    valueFromText: (t) => { const n = parseFloat(t.replace(",", ".")); return isNaN(n) ? value : Math.round(n * 10) }
    validator: null
    background: Rectangle { radius: 3; color: Theme.control }
    down.indicator: Item { width: 18; height: parent.height; Icon { anchors.centerIn: parent; name: "minus"; size: 10; color: Theme.textDim } }
    up.indicator: Item { x: parent.width - width; width: 18; height: parent.height; Icon { anchors.centerIn: parent; name: "plus"; size: 10; color: Theme.textDim } }
}
