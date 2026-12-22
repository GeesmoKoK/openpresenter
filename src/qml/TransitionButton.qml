import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Footer button for the global slide (orange) / media (purple) transition (SPEC §1.5, §1.8, §3.7):
// Cut, Dissolve (0.1–5.0 s), Advanced…
AbstractButton {
    id: b
    property string which: "slide"
    readonly property var t: which === "media" ? Transitions.media : Transitions.slide
    readonly property color tint: which === "media" ? Theme.media : Theme.live
    implicitWidth: row.implicitWidth + 10; implicitHeight: 24
    hoverEnabled: true
    background: Rectangle { radius: 4; color: b.down ? Theme.controlPressed : b.hovered ? Theme.controlHover : "transparent" }
    contentItem: Row {
        id: row
        spacing: 3; leftPadding: 4
        Icon { name: "transition"; size: 14; color: b.tint; filled: b.t.type !== "cut"; anchors.verticalCenter: parent.verticalCenter }
        Text { text: b.t.type === "cut" ? qsTr("Cut") : Number(b.t.duration).toFixed(1) + "s"; color: Theme.textDim; font.pixelSize: Theme.tiny; anchors.verticalCenter: parent.verticalCenter }
    }
    ToolTip.visible: hovered; ToolTip.delay: 500
    ToolTip.text: (which === "media" ? qsTr("Media Transition: ") : qsTr("Slide Transition: ")) + Transitions.label(t)
    onClicked: pop.open()
    Popup {
        id: pop
        y: -implicitHeight - 4
        width: 220; padding: 8
        background: Rectangle { radius: 8; color: Theme.panel; border.color: "#66000000" }
        contentItem: ColumnLayout {
            spacing: 4
            RadioButton { text: qsTr("Cut"); checked: b.t.type === "cut"; onClicked: Transitions.setGlobal(b.which, { type: "cut", duration: 0 }) }
            RadioButton { text: qsTr("Dissolve"); checked: b.t.type === "dissolve"; onClicked: Transitions.setGlobal(b.which, { type: "dissolve", duration: dur.value }) }
            RowLayout {
                Slider { id: dur; Layout.fillWidth: true; from: 0.1; to: 5; stepSize: 0.1; value: b.t.duration > 0 ? b.t.duration : 0.5
                         onMoved: Transitions.setGlobal(b.which, Object.assign({}, b.t, { type: b.t.type === "cut" ? "dissolve" : b.t.type, duration: value })) }
                Text { text: dur.value.toFixed(1) + "s"; color: Theme.text; font.pixelSize: Theme.small }
            }
            Text { visible: b.t.type !== "cut" && b.t.type !== "dissolve"; textFormat: Text.PlainText; text: Transitions.label(b.t); color: Theme.live; font.pixelSize: Theme.small }
            Button { Layout.fillWidth: true; text: qsTr("Advanced…"); onClicked: { pop.close(); Screens.openWindow("transitions:" + b.which) } }
        }
    }
}
