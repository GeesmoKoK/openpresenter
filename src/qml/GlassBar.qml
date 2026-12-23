import QtQuick
import QtQuick.Effects
import OpenPresenter

// A bar of smoked glass over the end of a list: what passes under it shows through, blurred.
// The list keeps `height` free after its last row. With `glass` off it is a plain bar.
Item {
    id: bar
    required property Item under           // must not contain the bar
    property bool glass: true
    implicitHeight: Theme.footerHeight
    ShaderEffectSource {
        id: behind
        readonly property point at: bar.mapToItem(bar.under, 0 * (bar.x + bar.y + bar.width + bar.under.width + bar.under.height), 0)   // again whenever one of them moves
        sourceItem: bar.glass && bar.visible ? bar.under : null
        sourceRect: Qt.rect(at.x, at.y, bar.width, bar.height)
        width: bar.width; height: bar.height
        visible: false
    }
    Rectangle { anchors.fill: parent; color: Theme.panel }   // the blur is see-through where the list is
    MultiEffect {
        anchors.fill: parent
        visible: bar.glass
        source: behind
        autoPaddingEnabled: false
        blurEnabled: true; blur: 1; blurMax: 32; saturation: 0.3
    }
    Rectangle { anchors.fill: parent; color: bar.glass ? Qt.rgba(0.16, 0.16, 0.16, 0.6) : Theme.toolbar }
    Rectangle { width: parent.width; height: 1; color: bar.glass ? Qt.rgba(1, 1, 1, 0.17) : Theme.separator }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onWheel: (w) => w.accepted = true }   // not for the slides below
}
