import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Screens ▸ Configure Screens… (Ctrl+Alt+1, SPEC §4.1): screens list | arrangement | output inspector.
ScreensToolWindow {
    id: win
    width: 1120; height: 680
    minimumWidth: 1040; minimumHeight: 520
    title: qsTr("Screens")
    property string sel: Screens.firstScreen("audience")
    property int outIdx: 0
    readonly property var cur: { if (Screens.revision < 0) return undefined; return sel ? Screens.screen(sel) : ({}) }
    readonly property var outs: cur.outputs || []
    readonly property var o: outs[Math.min(outIdx, outs.length - 1)] || null
    readonly property var displays: Screens.displays
    function setO(key, v) { Screens.setOutput(win.sel, Math.min(win.outIdx, win.outs.length - 1), key, v) }
    function setS(key, v) { Screens.setScreen(win.sel, key, v) }
    onSelChanged: outIdx = 0

    component Section: Text { textFormat: Text.PlainText; color: Theme.textDim; font.pixelSize: Theme.tiny; font.bold: true; topPadding: 8 }
    component Combo: ComboBox { Layout.fillWidth: true; implicitHeight: 24; font.pixelSize: Theme.small }
    component Check: CheckBox { font.pixelSize: Theme.small; implicitHeight: 22 }

    Menu {
        id: addMenu
        property string type: "audience"
        MenuRows {
            menu: addMenu; before: addEnd
            model: win.displays
            MenuItem { text: modelData.name + "  (" + modelData.width + "×" + modelData.height + ")" + (modelData.primary ? qsTr(" – main") : ""); onTriggered: win.sel = Screens.addScreen(addMenu.type, "single", modelData.name) }
        }
        MenuItem { id: addEnd; text: qsTr("NDI (requires NDI runtime)"); enabled: false }
        MenuSeparator {}
        MenuItem { text: qsTr("New Placeholder"); onTriggered: win.sel = Screens.addScreen(addMenu.type, "single") }
        MenuItem { text: qsTr("Mirrored…"); onTriggered: win.sel = Screens.addScreen(addMenu.type, "mirror") }
        MenuItem { text: qsTr("Grouped…"); onTriggered: win.sel = Screens.addScreen(addMenu.type, "grouped") }
        MenuItem { text: qsTr("Edge Blend…"); onTriggered: win.sel = Screens.addScreen(addMenu.type, "edgeblend") }
    }
    Menu {
        id: rowMenu
        property var s: ({})
        MenuItem { text: qsTr("Rename"); onTriggered: renameField.start(rowMenu.s.uuid) }
        MenuItem { text: rowMenu.s.enabled ? qsTr("Disable") : qsTr("Enable"); onTriggered: Screens.setScreen(rowMenu.s.uuid, "enabled", !rowMenu.s.enabled) }
        MenuItem { text: rowMenu.s.windowed ? qsTr("Close Windowed Output") : qsTr("Open Windowed Output"); onTriggered: Screens.toggleWindowedOutput(rowMenu.s.uuid) }
        MenuSeparator {}
        MenuItem { text: qsTr("Delete"); onTriggered: Screens.removeScreen(rowMenu.s.uuid) }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ---------------------------------------------------------------- screens list
        Rectangle {
            Layout.preferredWidth: 230; Layout.fillHeight: true
            color: Theme.panelAlt
            Flickable {
                id: list
                anchors.fill: parent; anchors.margins: 6
                clip: true
                contentHeight: listCol.implicitHeight
                Column {
                    id: listCol
                    width: list.width
                    Repeater {
                        model: ["audience", "stage"]
                        Column {
                            id: sect
                            readonly property string type: modelData
                            width: listCol.width
                            RowLayout {
                                width: parent.width
                                Text { Layout.fillWidth: true; text: sect.type === "stage" ? qsTr("Stage") : qsTr("Audience"); color: Theme.textDim; font.pixelSize: Theme.small; font.bold: true; topPadding: 6 }
                                ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 24; implicitHeight: 22; onClicked: { addMenu.type = sect.type; addMenu.popup() } ToolTip.text: qsTr("Add Screen") }
                            }
                            Repeater {
                                readonly property var rows: { if (Screens.revision < 0) return []; return Screens.screens.filter(s => s.type === sect.type) }
                                model: rows.length   // a number: a click that ends the typing of a name must still find its row
                                id: rep
                                delegate: Rectangle {
                                    required property int index
                                    readonly property var modelData: rep.rows[index] || ({ outputs: [{}] })
                                    width: listCol.width; height: 40;
                                    color: win.sel === modelData.uuid ? Theme.picked : ma.containsMouse ? Theme.controlHover : "transparent"
                                    opacity: modelData.enabled ? 1 : 0.45
                                    Column {
                                        anchors.verticalCenter: parent.verticalCenter; x: 8; width: parent.width - 16
                                        Text { textFormat: Text.PlainText; text: modelData.name; color: Theme.text; font.pixelSize: Theme.body; elide: Text.ElideRight; width: parent.width }
                                        Text {
                                            width: parent.width; elide: Text.ElideRight; color: win.sel === modelData.uuid ? "#DDE" : Theme.textDim; font.pixelSize: Theme.tiny
                                            text: modelData.width + "×" + modelData.height + " · " + ({ single: qsTr("Single"), mirror: qsTr("Mirror"), grouped: qsTr("Grouped"), edgeblend: qsTr("Edge Blend") })[modelData.arrangement]
                                                  + " · " + (modelData.outputs[0].display ? modelData.outputs[0].display + (modelData.outputs[0].connected ? "" : qsTr(" (offline)")) : qsTr("Placeholder"))
                                                  + (modelData.enabled ? "" : qsTr(" · Disabled"))
                                        }
                                    }
                                    MouseArea {
                                        id: ma; anchors.fill: parent; hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        onClicked: (e) => { win.sel = modelData.uuid; if (e.button === Qt.RightButton) { rowMenu.s = modelData; rowMenu.popup() } }
                                        onDoubleClicked: renameField.start(modelData.uuid)
                                    }
                                }
                            }
                        }
                    }
                }
            }
            TextField {
                id: renameField
                objectName: "renameBox"
                visible: false
                property string target
                width: parent.width - 12; x: 6; y: parent.height - height - 6
                function start(u) { target = u; text = Screens.screen(u).name; visible = true; forceActiveFocus(); selectAll() }
                function done() { if (visible) { visible = false; if (text.trim()) Screens.setScreen(target, "name", text) } }
                onAccepted: done()
                onActiveFocusChanged: if (!activeFocus) done()
                Keys.onEscapePressed: visible = false
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }

        // ---------------------------------------------------------------- arrangement
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 0
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 36; color: Theme.toolbar
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                    Text { textFormat: Text.PlainText; text: win.cur.name || ""; color: Theme.text; font.bold: true }
                    Text { text: win.cur.width ? win.cur.width + " × " + win.cur.height : ""; color: Theme.textDim; font.pixelSize: Theme.small }
                    Item { Layout.fillWidth: true }
                    Text { visible: win.cur.arrangement === "mirror" || win.cur.arrangement === "edgeblend"; text: qsTr("Outputs"); color: Theme.textDim; font.pixelSize: Theme.small }
                    SpinBox { visible: win.cur.arrangement === "mirror" || win.cur.arrangement === "edgeblend"; from: 1; to: 16; value: win.outs.length; implicitHeight: 24; onValueModified: win.setS("count", value) }
                    Text { visible: win.cur.arrangement === "grouped"; text: qsTr("Rows"); color: Theme.textDim; font.pixelSize: Theme.small }
                    SpinBox { visible: win.cur.arrangement === "grouped"; from: 1; to: 8; value: win.cur.rows || 1; implicitHeight: 24; onValueModified: win.setS("rows", value) }
                    Text { visible: win.cur.arrangement === "grouped"; text: qsTr("Columns"); color: Theme.textDim; font.pixelSize: Theme.small }
                    SpinBox { visible: win.cur.arrangement === "grouped"; from: 1; to: 8; value: win.cur.columns || 1; implicitHeight: 24; onValueModified: win.setS("columns", value) }
                }
            }
            Item {
                Layout.fillWidth: true; Layout.fillHeight: true
                // canvas with one box per output (unit rects); mirrored outputs fan out
                Item {
                    id: arr
                    readonly property bool mirror: win.cur.arrangement === "mirror"
                    readonly property real aspect: (win.cur.width || 16) / (win.cur.height || 9)
                    width: Math.min(parent.width - 60, (parent.height - 60) * aspect); height: width / aspect
                    anchors.centerIn: parent
                    Repeater {
                        model: win.outs
                        Rectangle {
                            readonly property bool selected: index === win.outIdx
                            x: arr.mirror ? index * 14 : modelData.ux * arr.width
                            y: arr.mirror ? index * 14 : modelData.uy * arr.height
                            width: arr.mirror ? arr.width - (win.outs.length - 1) * 14 : modelData.uw * arr.width
                            height: arr.mirror ? arr.height - (win.outs.length - 1) * 14 : modelData.uh * arr.height
                            z: selected ? 10 : index
                            color: selected ? "#2B3E5C" : "#2C2C30"
                            border.color: selected ? Theme.select : Theme.textDisabled; border.width: selected ? 2 : 1
                            opacity: win.cur.arrangement === "edgeblend" ? 0.85 : 1
                            Column {
                                anchors.centerIn: parent
                                Text { anchors.horizontalCenter: parent.horizontalCenter; textFormat: Text.PlainText; text: modelData.name || win.cur.name; color: Theme.text; font.bold: true }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; textFormat: Text.PlainText; text: (modelData.display || qsTr("Placeholder")) + " · " + modelData.width + "×" + modelData.height; color: Theme.textDim; font.pixelSize: Theme.small }
                            }
                            MouseArea { anchors.fill: parent; onClicked: win.outIdx = index }
                        }
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 40; color: Theme.toolbar
                RowLayout {
                    anchors.fill: parent; anchors.margins: 8
                    Button { implicitHeight: 26; text: qsTr("Test Patterns…"); onClicked: Screens.openWindow("testPatterns") }
                    Button { implicitHeight: 26; text: qsTr("Edit Looks…"); onClicked: Screens.openWindow("looks") }
                    Button { implicitHeight: 26; text: win.cur.windowed ? qsTr("Close Windowed Output") : qsTr("Open Windowed Output"); enabled: !!win.sel; onClicked: Screens.toggleWindowedOutput(win.sel) }
                    Item { Layout.fillWidth: true }
                    Text { text: Screens.screens.length > 16 ? qsTr("More than 16 screens may affect performance") : ""; color: Theme.warn; font.pixelSize: Theme.small }
                    Button { implicitHeight: 26; objectName: "screensDone"; text: qsTr("Done"); onClicked: win.close() }
                }
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.separator }

        // ---------------------------------------------------------------- inspector
        ColumnLayout {
            Layout.fillWidth: false; Layout.preferredWidth: 330; Layout.fillHeight: true   // nested layouts fill by default
            spacing: 0
            enabled: win.o !== null
            TabBar {
                id: tabs
                Layout.fillWidth: true
                readonly property var names: [qsTr("Hardware"), qsTr("Screen"), qsTr("Color"), qsTr("Alpha Key")].concat(win.cur.arrangement === "edgeblend" ? [qsTr("Edge Blend")] : [])
                Repeater { model: tabs.names; TabButton { text: modelData; font.pixelSize: Theme.small } }
            }
            ScrollView {
                Layout.fillWidth: true; Layout.fillHeight: true
                contentWidth: availableWidth
                StackLayout {
                    x: 10; width: parent.width - 20
                    currentIndex: tabs.currentIndex
                    // Hardware
                    ColumnLayout {
                        spacing: 6
                        Section { text: qsTr("Output") }
                        ScreensField {
                            label: qsTr("Device")
                            Combo {
                                model: [qsTr("None (Placeholder)")].concat(win.displays.map(d => d.name + " (" + d.width + "×" + d.height + ")"))
                                currentIndex: win.o ? win.displays.findIndex(d => d.name === win.o.display) + 1 : 0
                                onActivated: (i) => win.setO("display", i > 0 ? win.displays[i - 1].name : "")
                            }
                        }
                        ScreensField { label: qsTr("Resolution"); ScreensNumber { value: win.o ? win.o.width : 0; from: 16; to: 16384; onCommitted: (v) => win.setO("width", v) } Text { text: "×"; color: Theme.textDim } ScreensNumber { value: win.o ? win.o.height : 0; from: 16; to: 16384; onCommitted: (v) => win.setO("height", v) } }
                        ScreensField { label: qsTr("Refresh"); ScreensNumber { value: win.o ? win.o.refresh : 60; decimals: 2; suffix: "Hz"; from: 1; to: 480; onCommitted: (v) => win.setO("refresh", v) } }
                        ScreensField { label: qsTr("Aspect Lock"); Check { checked: win.o ? win.o.aspectLocked : true; onToggled: win.setO("aspectLocked", checked) } }
                        Section { text: qsTr("Info") }
                        Text { Layout.fillWidth: true; color: Theme.textDim; font.pixelSize: Theme.small; wrapMode: Text.Wrap
                               textFormat: Text.PlainText; text: win.o ? [qsTr("Name: ") + (win.o.display || "—"), qsTr("Vendor: ") + (win.o.vendor || "—"), qsTr("Model: ") + (win.o.model || "—"), qsTr("Serial: ") + (win.o.serial || "—"),
                                              qsTr("Status: ") + (win.o.display ? (win.o.connected ? qsTr("Connected") : qsTr("Not connected")) : qsTr("Placeholder"))].join("\n") : "" }
                        Section { text: qsTr("Format") }
                        ScreensField { label: qsTr("Format"); Combo { model: [qsTr("SDR"), qsTr("HDR Rec.2100 PQ"), qsTr("HDR Rec.2100 HLG")]; currentIndex: win.o ? win.o.renderFormat : 0; onActivated: (i) => win.setO("renderFormat", i) } }
                        ScreensField { label: qsTr("HDR Max Nits Offset"); ScreensNumber { value: win.o ? win.o.hdrNits : 0; onCommitted: (v) => win.setO("hdrNits", v) } }
                        ScreensField { label: qsTr("Video Delay"); ScreensNumber { value: win.o ? win.o.videoDelay : 0; from: 0; to: 30; suffix: qsTr("fr"); onCommitted: (v) => win.setO("videoDelay", v) } }
                        Section { text: qsTr("Key (SDI)") }
                        ScreensField { label: qsTr("Key Mode"); Combo { model: [qsTr("Internal"), qsTr("External")]; currentIndex: win.o ? win.o.keyMode : 0; onActivated: (i) => win.setO("keyMode", i) } }
                        ScreensField { label: qsTr("Blend"); Slider { Layout.fillWidth: true; from: 0; to: 1; value: win.o ? win.o.blend : 0; onMoved: win.setO("blend", value) } }
                    }
                    // Screen
                    ColumnLayout {
                        spacing: 6
                        ScreensField { label: qsTr("Name"); TextField { objectName: "screenName"; Layout.fillWidth: true; implicitHeight: 24; text: win.cur.name || ""; onEditingFinished: if (text !== win.cur.name) win.setS("name", text) } }
                        ScreensField { label: qsTr("Output Name"); TextField { Layout.fillWidth: true; implicitHeight: 24; text: win.o ? win.o.name : ""; onEditingFinished: win.setO("name", text) } }
                        ScreensField {
                            label: qsTr("Screen Color")
                            Check { checked: !!win.cur.colorEnabled; onToggled: win.setS("colorEnabled", checked) }
                            Repeater {
                                model: ["#000000", "#FFFFFF", "#1E3A8A", "#14532D", "#7F1D1D", "#00B140"]
                                Rectangle { width: 20; height: 20; color: modelData; border.color: !!win.cur.color && Qt.colorEqual(win.cur.color, modelData) ? Theme.select : Theme.textDisabled; border.width: 2
                                            MouseArea { anchors.fill: parent; onClicked: { win.setS("color", modelData); win.setS("colorEnabled", true) } } }
                            }
                        }
                        ScreensField { label: qsTr("Enabled"); Check { checked: win.cur.enabled !== false; onToggled: win.setS("enabled", checked) } }
                        ScreensField { label: qsTr("Position"); ScreensNumber { value: win.o ? win.o.x : 0; onCommitted: (v) => win.setO("x", v) } ScreensNumber { value: win.o ? win.o.y : 0; onCommitted: (v) => win.setO("y", v) } }
                        ScreensField { label: qsTr("Rotation"); ScreensNumber { value: win.o ? win.o.rotation : 0; decimals: 1; suffix: "°"; from: -360; to: 360; onCommitted: (v) => win.setO("rotation", v) } }
                        Section { text: qsTr("Corner Pinning") }
                        ScreensField { label: qsTr("Enable"); Check { checked: win.o ? win.o.cornerPin : false; onToggled: win.setO("cornerPin", checked) } }
                        Repeater {
                            model: [["tl", qsTr("Top Left")], ["tr", qsTr("Top Right")], ["bl", qsTr("Bottom Left")], ["br", qsTr("Bottom Right")]]
                            ScreensField {
                                label: modelData[1]
                                enabled: win.o ? win.o.cornerPin : false
                                ScreensNumber { decimals: 3; value: win.o ? win.o[modelData[0] + "x"] : 0; onCommitted: (v) => win.setO(modelData[0] + "x", v) }
                                ScreensNumber { decimals: 3; value: win.o ? win.o[modelData[0] + "y"] : 0; onCommitted: (v) => win.setO(modelData[0] + "y", v) }
                            }
                        }
                    }
                    // Color adjustment
                    ColumnLayout {
                        spacing: 6
                        Repeater {
                            model: [["gamma", qsTr("Gamma"), 0.1, 3, 1], ["blackLevel", qsTr("Black Level"), 0, 1, 0], ["red", qsTr("Red"), 0, 2, 1], ["green", qsTr("Green"), 0, 2, 1],
                                    ["blue", qsTr("Blue"), 0, 2, 1], ["brightness", qsTr("Brightness"), -1, 1, 0], ["contrast", qsTr("Contrast"), 0, 2, 1]]
                            ScreensField {
                                label: modelData[1]
                                Slider { Layout.fillWidth: true; from: modelData[2]; to: modelData[3]; value: win.o ? win.o[modelData[0]] : modelData[4]; onMoved: win.setO(modelData[0], value) }
                                ScreensNumber { Layout.fillWidth: false; implicitWidth: 56; decimals: 2; value: win.o ? win.o[modelData[0]] : modelData[4]; onCommitted: (v) => win.setO(modelData[0], v) }
                            }
                        }
                        Button { implicitHeight: 26; text: qsTr("Reset"); onClicked: { for (const k of [["gamma", 1], ["blackLevel", 0], ["red", 1], ["green", 1], ["blue", 1], ["brightness", 0], ["contrast", 1]]) win.setO(k[0], k[1]) } }
                    }
                    // Alpha key
                    ColumnLayout {
                        spacing: 6
                        ScreensField { label: qsTr("Alpha Key"); Combo { model: [qsTr("None"), qsTr("Premultiplied"), qsTr("Straight")]; currentIndex: win.o ? Math.max(0, win.o.alphaMode - 1) : 0; onActivated: (i) => win.setO("alphaMode", i + 1) } }
                        ScreensField {
                            label: qsTr("Key Output")
                            Combo {
                                model: [qsTr("None")].concat(win.displays.map(d => d.name))
                                currentIndex: win.o ? win.displays.findIndex(d => d.name === win.o.alphaDisplay) + 1 : 0
                                onActivated: (i) => win.setO("alphaDisplay", i > 0 ? win.displays[i - 1].name : "")
                            }
                        }
                        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textDisabled; font.pixelSize: Theme.small; text: qsTr("Sends the key (alpha) signal to a second display or the device's second connector.") }
                    }
                    // Edge blend
                    ColumnLayout {
                        spacing: 6
                        Repeater {
                            model: win.cur.blends || []
                            ColumnLayout {
                                Layout.fillWidth: true
                                Section { text: qsTr("Blend %1 ↔ %2").arg(index + 1).arg(index + 2) }
                                ScreensField { label: qsTr("Width"); ScreensNumber { value: modelData.width; from: 0; to: 4000; suffix: "px"; onCommitted: (v) => Screens.setEdgeBlend(win.sel, index, "width", v) } }
                                ScreensField { label: qsTr("Mode"); Combo { model: [qsTr("Linear"), qsTr("Cubic"), qsTr("Quadratic")]; currentIndex: modelData.mode; onActivated: (i) => Screens.setEdgeBlend(win.sel, index, "mode", i) } }
                                ScreensField { label: qsTr("Radius"); Slider { Layout.fillWidth: true; from: 0; to: 2; value: modelData.radius; onMoved: Screens.setEdgeBlend(win.sel, index, "radius", value) } }
                                ScreensField { label: qsTr("Intensity"); Slider { Layout.fillWidth: true; from: 0; to: 2; value: modelData.intensity; onMoved: Screens.setEdgeBlend(win.sel, index, "intensity", value) } }
                                ScreensField { label: qsTr("Black Level"); Slider { Layout.fillWidth: true; from: 0; to: 1; value: modelData.blackLevel; onMoved: Screens.setEdgeBlend(win.sel, index, "blackLevel", value) } }
                            }
                        }
                    }
                }
            }
        }
    }
}
