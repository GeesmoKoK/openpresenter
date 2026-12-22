import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// More > CCLI Editor (SPEC §3.2.7): the copyright record of each presentation of the current library.
// When and how it is shown on the audience screens: Settings > General > Copyright Display.
ShowControlsWindow {
    id: win
    property string path: App.selectedPath
    property var data: ({})
    width: 720; height: 420
    title: qsTr("CCLI Editor")
    function load() { data = path ? SlideOps.ccli(path) : ({}) }
    function set(key, value) { if (String(data[key] ?? "") === String(value)) return; const m = Object.assign({}, data); m[key] = value; SlideOps.setCcli(path, m); load() }
    onPathChanged: load()
    onVisibleChanged: if (visible) { path = App.selectedPath; load() }

    RowLayout {
        anchors.fill: parent; spacing: 0
        ListView {
            id: docs
            Layout.preferredWidth: 260; Layout.fillHeight: true
            clip: true
            model: App.documents
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                width: docs.width; height: Theme.rowHeight
                color: win.path === modelData.path ? Theme.select : "transparent"
                Text { x: 10; width: parent.width - 14; anchors.verticalCenter: parent.verticalCenter; textFormat: Text.PlainText; text: modelData.name; color: Theme.text; elide: Text.ElideRight; font.pixelSize: Theme.body }
                MouseArea { anchors.fill: parent; onClicked: { win.contentItem.forceActiveFocus(); win.path = modelData.path } }
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }
        GridLayout {
            Layout.fillWidth: true; Layout.margins: 16; Layout.alignment: Qt.AlignTop
            columns: 2; rowSpacing: 8; columnSpacing: 10
            enabled: win.path.length > 0
            Repeater {
                model: [["title", qsTr("Song Title")], ["author", qsTr("Author")], ["artist", qsTr("Artist Credits")], ["publisher", qsTr("Publisher")],
                        ["album", qsTr("Album")], ["year", qsTr("Copyright Year")], ["song", qsTr("CCLI Song Number")]]
                RowLayout {
                    Layout.columnSpan: 2
                    readonly property bool number: modelData[0] === "year" || modelData[0] === "song"
                    Label { text: modelData[1]; color: Theme.textDim; Layout.preferredWidth: 140 }
                    ShowControlsField {
                        objectName: "ccli_" + modelData[0]
                        Layout.fillWidth: true
                        text: parent.number ? (win.data[modelData[0]] || "") : (win.data[modelData[0]] ?? "")
                        validator: parent.number ? numbers : null
                        onEditingFinished: win.set(modelData[0], text)
                    }
                }
            }
            ShowControlsCheck { objectName: "ccli_display"; Layout.columnSpan: 2; text: qsTr("Display copyright"); checked: !!win.data.display; onToggled: win.set("display", checked) }
            Label { Layout.columnSpan: 2; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textDim; font.pixelSize: Theme.small
                    text: Prefs.value("ccli/display", false) ? "" : qsTr("Copyright display is off: turn it on in Settings ▸ General.") }
        }
    }
    IntValidator { id: numbers; bottom: 0; top: 2147483647 }
}
