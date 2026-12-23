import QtQuick
import QtQuick.Controls as C
import OpenPresenter

// Flat dialog; shadows QtQuick.Controls' Dialog in every file that imports OpenPresenter last.
C.Dialog {
    id: d
    padding: 16; topPadding: 6
    readonly property bool message: opened && standardButtons === C.Dialog.Ok   // nothing to decide: Return closes it
    onMessageChanged: KeyMap.message = message
    Shortcut { sequences: ["Return", "Enter"]; enabled: d.message; onActivated: d.accept() }
    background: Rectangle { color: Theme.panelAlt; border.color: Theme.controlHover }
    header: Text {
        visible: d.title.length > 0
        text: d.title; textFormat: Text.PlainText
        color: Theme.text; font.family: Theme.font; font.pixelSize: 14; font.weight: Font.DemiBold
        leftPadding: 16; rightPadding: 16; topPadding: 14; bottomPadding: 6
        elide: Text.ElideRight
    }
    footer: C.DialogButtonBox {
        visible: count > 0
        padding: 12; spacing: 8
        alignment: Qt.AlignRight
        background: null
        delegate: Button { implicitWidth: Math.max(72, implicitContentWidth + 24); highlighted: C.DialogButtonBox.buttonRole === C.DialogButtonBox.AcceptRole }
    }
}
