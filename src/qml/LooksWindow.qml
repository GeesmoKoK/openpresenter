import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Screens ▸ Edit Looks… (Ctrl+Shift+1, SPEC §4.3): look presets | per-screen layer grid.
ScreensToolWindow {
    id: win
    width: 980; height: 560
    minimumWidth: 760; minimumHeight: 420
    title: qsTr("Looks")
    property string sel: Screens.liveLook
    readonly property var look: { if (Screens.revision < 0) return undefined; return Screens.looks.find(l => l.uuid === win.sel) || Screens.looks[0] || ({}) }
    readonly property var audience: { if (Screens.revision < 0) return undefined; return Screens.screensOfType("audience", false) }
    readonly property var masks: { if (Screens.revision < 0) return undefined; return Screens.masks }
    // every theme slide: {name, value: "file#slide"}
    readonly property var themes: [].concat(...Themes.themes.map(t => t.slides.map((s, i) => ({ name: t.slides.length > 1 ? t.name + " ▸ " + (s || i + 1) : t.name, value: t.path + "#" + i }))))
    readonly property var rows: [["mask", qsTr("Mask")], ["messages", qsTr("Messages")], ["props", qsTr("Props")], ["announcements", qsTr("Announcements")],
                                 ["slide", qsTr("Presentation")], ["media", qsTr("Media")], ["liveVideo", qsTr("Video Input")]]

    Menu {
        id: lookMenu
        property string target
        MenuItem { text: qsTr("Make Live"); onTriggered: Screens.makeLookLive(lookMenu.target) }
        MenuItem { text: qsTr("Duplicate"); onTriggered: win.sel = Screens.addLook("", lookMenu.target) }
        MenuSeparator {}
        MenuItem { text: qsTr("Delete"); enabled: Screens.looks.length > 1; onTriggered: Screens.removeLook(lookMenu.target) }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.preferredWidth: 220; Layout.fillHeight: true
            color: Theme.panelAlt
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 6
                RowLayout {
                    Text { Layout.fillWidth: true; text: qsTr("Looks"); color: Theme.textDim; font.bold: true; font.pixelSize: Theme.small }
                    ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 24; implicitHeight: 22; onClicked: win.sel = Screens.addLook(); ToolTip.text: qsTr("New Look") }
                }
                ListView {
                    id: looksList
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    model: Screens.looks
                    delegate: Rectangle {
                        objectName: "look-" + modelData.name
                        required property var modelData
                        width: ListView.view.width; height: 28;
                        color: win.sel === modelData.uuid ? Theme.picked : "transparent"
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.name; color: Theme.text; elide: Text.ElideRight }
                            Text { visible: Screens.liveLook === modelData.uuid; text: qsTr("LIVE"); color: Theme.live; font.pixelSize: Theme.tiny; font.bold: true }
                        }
                        MouseArea {
                            anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: (e) => { looksList.forceActiveFocus(); win.sel = modelData.uuid; if (e.button === Qt.RightButton) { lookMenu.target = modelData.uuid; lookMenu.popup() } }
                            onDoubleClicked: Screens.makeLookLive(modelData.uuid)
                        }
                    }
                }
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 0
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 40; color: Theme.toolbar
                RowLayout {
                    anchors.fill: parent; anchors.margins: 8
                    TextField {   // rename by clicking the name in the header
                        Layout.preferredWidth: 260; implicitHeight: 26
                        objectName: "lookName"
                        text: win.look.name || ""
                        font.bold: true
                        background: Rectangle { color: parent.activeFocus ? Theme.control : "transparent" }
                        onEditingFinished: if (text !== win.look.name) Screens.renameLook(win.sel, text)
                    }
                    Item { Layout.fillWidth: true }
                    Button { implicitHeight: 26; text: qsTr("Edit Masks…"); onClicked: Screens.openWindow("masks") }
                }
            }
            ScrollView {
                Layout.fillWidth: true; Layout.fillHeight: true
                contentWidth: grid.implicitWidth + 24
                GridLayout {
                    id: grid
                    x: 12; y: 12
                    columns: win.audience.length + 1
                    columnSpacing: 16; rowSpacing: 8
                    Item { Layout.preferredWidth: 110 }
                    Repeater { model: win.audience; Text { textFormat: Text.PlainText; text: modelData.name; color: Theme.text; font.bold: true; elide: Text.ElideRight; Layout.preferredWidth: 170; Layout.maximumWidth: 170 } }
                    Repeater {
                        model: win.rows.length * (win.audience.length + 1)
                        Loader {
                            readonly property int row: Math.floor(index / (win.audience.length + 1))
                            readonly property int col: index % (win.audience.length + 1) - 1
                            readonly property string key: win.rows[row][0]
                            readonly property var scr: col >= 0 ? win.audience[col] : null
                            readonly property var layers: { if (Screens.revision < 0) return undefined; return scr ? Screens.lookLayers(win.sel, scr.uuid) : ({}) }
                            sourceComponent: col < 0 ? labelC : key === "mask" ? maskC : checkC
                        }
                    }
                }
            }
            Component { id: labelC; Text { text: win.rows[parent.row][1]; color: Theme.textDim; font.pixelSize: Theme.small } }
            Component {
                id: checkC
                RowLayout {
                    CheckBox {
                        checked: !!parent.parent.layers[parent.parent.key]
                        onToggled: Screens.setLookLayer(win.sel, parent.parent.scr.uuid, parent.parent.key, checked)
                    }
                    ComboBox {   // alternate theme for the presentation layer
                        visible: parent.parent.key === "slide"
                        implicitHeight: 24; implicitWidth: 130; font.pixelSize: Theme.small
                        model: [qsTr("No Theme")].concat(win.themes.map(t => t.name))
                        currentIndex: win.themes.findIndex(t => t.value === parent.parent.layers.theme) + 1
                        onActivated: (i) => Screens.setLookLayer(win.sel, parent.parent.scr.uuid, "theme", i > 0 ? win.themes[i - 1].value : "")
                        ToolTip.visible: hovered; ToolTip.text: qsTr("Alternate theme: restyles the text on this screen, the presentation stays as it is")
                    }
                }
            }
            Component {
                id: maskC
                ComboBox {
                    implicitHeight: 24; implicitWidth: 170; font.pixelSize: Theme.small
                    model: [qsTr("None")].concat(win.masks.map(m => m.name))
                    currentIndex: win.masks.findIndex(m => m.uuid === parent.layers.mask) + 1
                    onActivated: (i) => Screens.setLookLayer(win.sel, parent.scr.uuid, "mask", i > 0 ? win.masks[i - 1].uuid : "")
                }
            }
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 44; color: Theme.toolbar
                RowLayout {
                    anchors.fill: parent; anchors.margins: 8
                    Text { text: qsTr("Look Transition"); color: Theme.textDim; font.pixelSize: Theme.small }
                    Slider { id: dur; Layout.preferredWidth: 160; from: 0; to: 5; stepSize: 0.1; value: win.look.duration || 0; onMoved: Screens.setLookDuration(win.sel, value) }
                    Text { text: dur.value === 0 ? qsTr("Cut") : dur.value.toFixed(1) + " s"; color: Theme.text; font.pixelSize: Theme.small; Layout.preferredWidth: 40 }
                    CheckBox { text: qsTr("Enable Identify"); checked: Screens.identify; onToggled: Screens.identify = checked; font.pixelSize: Theme.small }
                    Item { Layout.fillWidth: true }
                    Button { implicitHeight: 26; text: Screens.liveLook === win.sel ? qsTr("Live") : qsTr("Make Live"); enabled: Screens.liveLook !== win.sel; onClicked: Screens.makeLookLive(win.sel) }
                    Button { implicitHeight: 26; text: qsTr("Done"); onClicked: { Screens.identify = false; win.close() } }
                }
            }
        }
    }
}
