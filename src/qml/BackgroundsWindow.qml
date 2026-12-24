import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenPresenter

// Motion Background… (Media Bin): picks one of the backgrounds the program draws while they are shown, its colours and
// movement, and puts it in the Media Bin as a cue like any other. Edit Background… opens it again with its settings.
ScreensToolWindow {
    id: win
    objectName: "backgroundsWindow"
    width: 1040; height: 640
    minimumWidth: 820; minimumHeight: 480
    title: file ? qsTr("Edit Background") : qsTr("New Motion Background")
    property string file             // the one being edited, "" for a new one
    property var recipe: Backgrounds.types[0]
    readonly property var kind: Backgrounds.types.find(t => t.type === recipe.type) || Backgrounds.types[0]
    function start(type) { return { type: type.type, colors: type.colors, soft: type.soft, speed: 1, size: 0.5, amount: 0.5, dim: 0, seed: 0 } }
    function openNew() { file = ""; recipe = start(Backgrounds.types[0]); called.text = kind.name; open1() }
    function edit(f, name) { const r = Backgrounds.read(f); if (!r.type) return; file = f; recipe = r; called.text = name; open1() }
    function open1() { failed.visible = false; show(); raise(); requestActivate(); types.positionViewAtIndex(Math.max(0, Backgrounds.types.findIndex(t => t.type === recipe.type)), ListView.Contain) }
    function set(key, value) { recipe = Object.assign({}, recipe, { [key]: value }) }
    function pick(type) {
        const named = !called.text.trim() || called.text === kind.name   // a name of one's own stays
        recipe = Object.assign({}, recipe, { type: type.type, soft: type.soft, colors: type.colors })
        if (named) called.text = kind.name
    }
    function save(over) {
        const r = recipe, name = called.text, target = over ? file : ""
        const done = picture => {
            const f = Backgrounds.save(name, r, picture, target)
            failed.visible = !f
            if (!f) return
            if (!over) MediaPlaylists.addFiles([f])
            win.close()
        }
        if (!big.grabToImage(g => done(g.image), Qt.size(1920, 1080))) done(undefined)
    }
    Shortcut { sequence: "Escape"; onActivated: win.close() }

    component Knob: RowLayout {
        id: knob
        property string label
        property string key
        property real most: 1
        Layout.fillWidth: true
        Text { text: knob.label; color: Theme.textDim; font.pixelSize: Theme.small; Layout.preferredWidth: 70 }
        Slider { objectName: "bg_" + knob.key; Layout.fillWidth: true; to: knob.most; value: win.recipe[knob.key] ?? 0; onMoved: win.set(knob.key, value); Accessible.name: knob.label }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        ListView {
            id: types
            objectName: "backgroundTypes"
            Layout.fillHeight: true; Layout.preferredWidth: 176
            clip: true; focus: true
            boundsBehavior: Flickable.StopAtBounds
            model: Backgrounds.types
            currentIndex: Backgrounds.types.findIndex(t => t.type === win.recipe.type)
            keyNavigationEnabled: false
            Keys.onDownPressed: if (currentIndex + 1 < count) win.pick(Backgrounds.types[currentIndex + 1])
            Keys.onUpPressed: if (currentIndex > 0) win.pick(Backgrounds.types[currentIndex - 1])
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: cell
                required property var modelData
                required property int index
                objectName: "type_" + modelData.type
                width: 176; height: 114
                color: ListView.isCurrentItem ? Theme.picked : hover.hovered ? Theme.highlight : "transparent"
                HoverHandler { id: hover }
                TapHandler { onTapped: { types.forceActiveFocus(); win.pick(cell.modelData) } }
                GeneratedBackground { x: 8; y: 8; width: 152; height: 85.5; recipe: win.start(cell.modelData); running: win.visible }
                Text { textFormat: Text.PlainText; x: 8; y: 95; text: cell.modelData.name; color: Theme.text; font.pixelSize: Theme.small }
            }
        }
        Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 1; color: Theme.separator }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 14
            spacing: 12
            Item {
                id: room
                Layout.fillWidth: true; Layout.fillHeight: true
                GeneratedBackground {
                    id: big
                    objectName: "backgroundPreview"
                    anchors.centerIn: parent
                    width: Math.min(room.width, room.height * 16 / 9); height: width * 9 / 16
                    recipe: win.recipe
                    running: win.visible
                }
                Text {   // to see whether words can be read on it
                    anchors.centerIn: big
                    visible: words.checked
                    text: qsTr("Holy, holy, holy!\nLord God Almighty!")
                    horizontalAlignment: Text.AlignHCenter
                    color: "white"; font.pixelSize: big.height * 0.1; font.weight: Font.DemiBold
                }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 28
                ColumnLayout {
                    Layout.alignment: Qt.AlignTop; spacing: 8
                    Text { text: qsTr("Colors"); color: Theme.textDim; font.pixelSize: Theme.small }
                    Grid {
                        columns: 6; spacing: 6
                        Repeater {
                            model: Backgrounds.palettes
                            Rectangle {
                                id: pal
                                required property var modelData
                                readonly property bool on: pal.modelData.colors.every((c, i) => Qt.colorEqual(c, win.recipe.colors[i]))
                                objectName: "palette_" + modelData.name
                                width: 48; height: 24
                                color: "transparent"
                                border.width: on ? 2 : 0; border.color: Theme.text
                                Row { anchors.fill: parent; anchors.margins: pal.on ? 3 : 0; Repeater { model: pal.modelData.colors; Rectangle { required property string modelData; width: parent.width / 4; height: parent.height; color: modelData } } }
                                HoverHandler { id: over }
                                ToolTip.visible: over.hovered; ToolTip.text: modelData.name; ToolTip.delay: 500
                                activeFocusOnTab: true
                                Accessible.role: Accessible.Button; Accessible.name: modelData.name
                                Keys.onSpacePressed: win.set("colors", pal.modelData.colors)
                                Rectangle { anchors.fill: parent; anchors.margins: -2; color: "transparent"; border.color: Theme.select; visible: pal.activeFocus }
                                TapHandler { onTapped: win.set("colors", pal.modelData.colors) }
                            }
                        }
                    }
                    Row {
                        spacing: 6
                        Repeater {
                            model: 4
                            Rectangle {
                                required property int index
                                objectName: "color_" + index
                                width: 48; height: 24; color: win.recipe.colors[index]
                                border.color: activeFocus ? Theme.select : Theme.controlHover; border.width: activeFocus ? 2 : 1
                                activeFocusOnTab: true
                                function choose() { dlg.at = index; dlg.selectedColor = win.recipe.colors[index]; dlg.open() }
                                Keys.onSpacePressed: choose()
                                Accessible.role: Accessible.Button; Accessible.name: qsTr("Color %1").arg(index + 1)
                                HoverHandler { id: at; cursorShape: Qt.PointingHandCursor }
                                ToolTip.visible: at.hovered; ToolTip.delay: 500
                                ToolTip.text: [qsTr("Ground"), qsTr("Body"), qsTr("Accent"), qsTr("Light")][index]
                                TapHandler { onTapped: choose() }
                            }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 6
                    Knob { label: qsTr("Speed"); key: "speed"; most: 4 }
                    Knob { label: qsTr("Size"); key: "size" }
                    Knob { label: qsTr("Amount"); key: "amount" }
                    Knob { label: qsTr("Darken"); key: "dim" }
                }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                Button { objectName: "backgroundShuffle"; text: qsTr("Another Shape"); onClicked: win.set("seed", Math.round(Math.random() * 1000) / 10) }
                CheckBox { id: words; text: qsTr("Sample text"); checked: true }
                Text { id: failed; visible: false; text: qsTr("It could not be saved"); color: Theme.warn }
                Item { Layout.fillWidth: true }
                TextField { id: called; objectName: "backgroundName"; Layout.preferredWidth: 190; visible: !win.file; placeholderText: qsTr("Name"); Accessible.name: qsTr("Name") }
                Button { text: qsTr("Save as New"); visible: !!win.file; enabled: big.grown === 1; onClicked: win.save(false) }
                Button { objectName: "backgroundSave"; text: win.file ? qsTr("Save") : qsTr("Add to Media Bin"); highlighted: true; enabled: big.grown === 1; onClicked: win.save(!!win.file) }
            }
        }
    }
    ColorDialog {
        id: dlg
        property int at: 0
        onAccepted: { const l = win.recipe.colors.slice(); l[at] = selectedColor.toString(); win.set("colors", l) }
    }
}
