import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// What a linked object shows: its source and the like. The same in the slide editor and the Stage Editor.
ColumnLayout {
    id: root
    property var ed        // as in EditorInspector
    readonly property var options: {   // StageLayouts::linkOptions, and those that need more than the object
        const p = ed.props, out = (p["link.options"] || []).slice()
        if (p.link === "elementText") {
            const names = ed.elements.map(e => e.name)
            out.push({ key: "element", label: qsTr("Object"), value: p["link.element"], values: names, names: names })
            out.push({ key: "transform", label: qsTr("Text"), value: p["link.transform"], values: [0, 1, 2, 3], names: [qsTr("As it is"), qsTr("Without line returns"), qsTr("One word per line"), qsTr("One character per line")] })
        }
        if (p.link === "fileFeed") out.push({ key: "file", label: qsTr("File"), value: p["link.file"], hint: qsTr("Path of a text file") })
        return out
    }
    visible: options.length > 0
    Layout.fillWidth: true
    spacing: 5
    Repeater {
        model: root.options.length
        RowLayout {
            id: row
            required property int index
            readonly property var o: root.options[index] || ({})
            Layout.fillWidth: true
            Text { textFormat: Text.PlainText; text: row.o.label || ""; color: Theme.textDim; font.pixelSize: Theme.small; Layout.preferredWidth: 78; elide: Text.ElideRight }
            ComboBox {
                id: box
                objectName: "linkOption_" + (row.o.key || "")
                visible: !!row.o.names
                Layout.fillWidth: true; implicitHeight: 24; font.pixelSize: Theme.small
                model: row.o.names || []
                readonly property int bound: row.o.values ? row.o.values.indexOf(row.o.value) : -1
                currentIndex: bound
                // bound again first: the choice may replace this row
                onActivated: (i) => { const o = row.o; currentIndex = Qt.binding(() => box.bound); root.ed.setProp("link." + o.key, o.values[i]) }
            }
            TextField {
                id: field
                objectName: "linkText_" + (row.o.key || "")
                visible: !row.o.names
                Layout.fillWidth: true; implicitHeight: 24; font.pixelSize: Theme.small
                color: Theme.text
                placeholderText: row.o.hint || ""
                background: Rectangle { color: Theme.control; radius: 4; border.color: field.activeFocus ? Theme.select : "transparent" }
                text: row.o.names ? "" : row.o.value || ""
                onEditingFinished: { const o = row.o, t = text; text = Qt.binding(() => row.o.names ? "" : row.o.value || ""); if (!o.names && t !== (o.value || "")) root.ed.setProp("link." + o.key, t) }
            }
        }
    }
}
