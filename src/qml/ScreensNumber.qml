import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Numeric text field: shows `value`, emits committed(number) on Enter / focus loss.
TextField {
    id: f
    property real value: 0
    property int decimals: 0
    property real from: -1e9
    property real to: 1e9
    property string suffix: ""
    signal committed(real value)
    Layout.fillWidth: true
    implicitWidth: 70; implicitHeight: 24
    font.pixelSize: Theme.small
    color: Theme.text
    selectByMouse: true
    horizontalAlignment: TextInput.AlignRight
    rightPadding: suffix ? 22 : 6
    text: Number(value).toFixed(decimals)
    validator: DoubleValidator { bottom: f.from; top: f.to }
    background: Rectangle { radius: 4; color: Theme.control; border.color: f.activeFocus ? Theme.select : "transparent" }
    Text { anchors.right: parent.right; anchors.rightMargin: 5; anchors.verticalCenter: parent.verticalCenter; text: f.suffix; color: Theme.textDisabled; font.pixelSize: Theme.tiny }
    onEditingFinished: { const v = Math.max(from, Math.min(to, Number(text))); if (!isNaN(v) && v !== value) committed(v); text = Qt.binding(() => Number(f.value).toFixed(f.decimals)) }
}
