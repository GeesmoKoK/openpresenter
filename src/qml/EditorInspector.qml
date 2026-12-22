import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import OpenPresenter

// Editor inspector (SPEC §3.2.2–3.2.6). Object selected: Text / Shape / Build.
// Nothing selected: Slide / Build / Presentation. Every field reads EditorOps.props[key]
// and writes EditorOps.setProp(key, value).
Rectangle {
    id: insp
    color: Theme.panel
    readonly property var p: EditorOps.props
    readonly property bool hasObject: (p.selected || 0) > 0
    property int objectTab: 0
    property int slideTab: 0
    signal openMediaFile()
    readonly property var linkKinds: StageLayouts.objectKinds.filter(k => ["currentSlide", "nextSlide", "groupColor", "captureColor", "arrangement", "screen", "text", "shape"].indexOf(k.kind) < 0)
    readonly property var conditionTypes: [
        { type: 10, name: qsTr("Object has text") }, { type: 11, name: qsTr("Object has no text") },
        { type: 20, name: qsTr("Timer has time remaining") }, { type: 21, name: qsTr("Timer has expired") }, { type: 22, name: qsTr("Timer is running") }, { type: 23, name: qsTr("Timer is not running") },
        { type: 30, name: qsTr("Video has time remaining") }, { type: 31, name: qsTr("Video has ended") }, { type: 32, name: qsTr("Video is running") }, { type: 33, name: qsTr("Video is not running") },
        { type: 34, name: qsTr("Video is looping") }, { type: 35, name: qsTr("Video is not looping") },
        { type: 40, name: qsTr("Audio has time remaining") }, { type: 41, name: qsTr("Audio has ended") }, { type: 42, name: qsTr("Audio is running") }, { type: 43, name: qsTr("Audio is not running") },
        { type: 50, name: qsTr("Capture is active") }, { type: 51, name: qsTr("Capture is inactive") }, { type: 60, name: qsTr("Video input is active") }, { type: 61, name: qsTr("Video input is inactive") }]
    readonly property var keyNames: { const k = ["C", "C#", "Db", "D", "D#", "Eb", "E", "F", "F#", "Gb", "G", "G#", "Ab", "A", "A#", "Bb", "B", "Cb"]; return [""].concat(k, k.map(x => x + "m")) }

    // ---------------------------------------------------------------- field components
    component Sec: ColumnLayout {
        id: sec
        property string title
        property bool open: true
        property bool checkable: false
        property string checkKey
        default property alias content: body.data
        Layout.fillWidth: true
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 26
            color: Theme.panelAlt
            Rectangle { width: parent.width; height: 1; color: Theme.highlight }
            Icon { x: 6; anchors.verticalCenter: parent.verticalCenter; name: "chevron"; size: 12; color: Theme.textDim; rotation: sec.open ? 0 : -90 }
            Text { x: 22; anchors.verticalCenter: parent.verticalCenter; text: sec.title; color: Theme.text; font.pixelSize: Theme.small; font.weight: Font.DemiBold }
            MouseArea { anchors.fill: parent; onClicked: sec.open = !sec.open }
            CheckBox {
                id: secCheck
                visible: sec.checkable
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                padding: 6
                indicator: Tick { on: secCheck.checked; anchors.centerIn: parent }
                implicitWidth: 28; implicitHeight: 26
                checked: !!EditorOps.props[sec.checkKey]
                onToggled: { EditorOps.setProp(sec.checkKey, checked); checked = Qt.binding(() => !!EditorOps.props[sec.checkKey]) }
            }
        }
        ColumnLayout {
            id: body
            visible: sec.open
            Layout.fillWidth: true
            Layout.margins: 8
            spacing: 5
        }
    }
    component Lbl: Text { color: Theme.textDim; font.pixelSize: Theme.small; Layout.preferredWidth: 78; elide: Text.ElideRight }
    component Num: RowLayout {
        id: num
        property string label
        property string key
        property real from: -100000
        property real to: 100000
        property real step: 1
        property int decimals: 0
        property real factor: 1      // display = value * factor (e.g. opacity as %)
        property string suffix
        Layout.fillWidth: true
        Lbl { text: num.label; visible: num.label.length > 0 }
        TextField {
            id: tf
            Layout.fillWidth: true
            implicitHeight: 24
            font.pixelSize: Theme.small
            color: Theme.text
            selectByMouse: true
            horizontalAlignment: Text.AlignRight
            background: Rectangle { color: Theme.control; radius: 4; border.color: tf.activeFocus ? Theme.select : "transparent" }
            readonly property real value: Number(EditorOps.props[num.key] || 0) * num.factor
            text: value.toFixed(num.decimals) + num.suffix
            function commit(v) {
                v = Math.max(num.from, Math.min(num.to, v))
                EditorOps.setProp(num.key, v / num.factor)
                text = Qt.binding(() => tf.value.toFixed(num.decimals) + num.suffix)
            }
            onEditingFinished: { const v = parseFloat(text); if (!isNaN(v)) commit(v); else text = Qt.binding(() => tf.value.toFixed(num.decimals) + num.suffix) }
            Keys.onUpPressed: commit(value + num.step)
            Keys.onDownPressed: commit(value - num.step)
            WheelHandler { onWheel: (w) => tf.commit(tf.value + (w.angleDelta.y > 0 ? num.step : -num.step)) }
        }
    }
    component Tick: Rectangle {
        property bool on
        implicitWidth: 14; implicitHeight: 14; radius: 3
        color: on ? Theme.select : Theme.control
        border.color: on ? Theme.select : Theme.textDisabled
        Icon { anchors.centerIn: parent; visible: parent.on; name: "check"; size: 12; stroke: 2.6; color: "white" }
    }
    component Chk: CheckBox {
        id: chk
        property string key
        padding: 2
        spacing: 6
        indicator: Tick { on: chk.checked; x: 2; anchors.verticalCenter: chk.verticalCenter }
        contentItem: Text { text: chk.text; font: chk.font; color: Theme.text; leftPadding: 20; verticalAlignment: Text.AlignVCenter }
        font.pixelSize: Theme.small
        checked: !!EditorOps.props[key]
        onToggled: { EditorOps.setProp(key, checked); checked = Qt.binding(() => !!EditorOps.props[key]) }
    }
    component Combo: RowLayout {
        id: cb
        property string label
        property string key
        property var options: []
        property var values: null        // defaults to option index
        Layout.fillWidth: true
        Lbl { text: cb.label; visible: cb.label.length > 0 }
        ComboBox {
            id: box
            Layout.fillWidth: true
            implicitHeight: 24
            font.pixelSize: Theme.small
            model: cb.options
            readonly property int bound: cb.values ? cb.values.indexOf(EditorOps.props[cb.key]) : Number(EditorOps.props[cb.key] || 0)
            currentIndex: bound
            onActivated: (i) => { EditorOps.setProp(cb.key, cb.values ? cb.values[i] : i); currentIndex = Qt.binding(() => box.bound) }
        }
    }
    component Clr: RowLayout {
        id: clr
        property string label
        property string key
        Layout.fillWidth: true
        Lbl { text: clr.label; visible: clr.label.length > 0 }
        Rectangle {
            Layout.preferredWidth: 44; Layout.preferredHeight: 20
            radius: 3; border.color: Theme.controlHover
            color: EditorOps.props[clr.key] || "transparent"
            MouseArea { anchors.fill: parent; onClicked: dlg.open() }
        }
        Item { Layout.fillWidth: true }
        ColorDialog {
            id: dlg
            selectedColor: EditorOps.props[clr.key] || "white"
            options: ColorDialog.ShowAlphaChannel
            onAccepted: EditorOps.setProp(clr.key, selectedColor)
        }
    }
    component Txt: RowLayout {
        id: tx
        property string label
        property string key
        property string placeholder
        Layout.fillWidth: true
        Lbl { text: tx.label; visible: tx.label.length > 0 }
        TextField {
            id: tfield
            Layout.fillWidth: true
            implicitHeight: 24
            font.pixelSize: Theme.small
            color: Theme.text
            placeholderText: tx.placeholder
            background: Rectangle { color: Theme.control; radius: 4; border.color: tfield.activeFocus ? Theme.select : "transparent" }
            text: EditorOps.props[tx.key] || ""
            onEditingFinished: { EditorOps.setProp(tx.key, text); text = Qt.binding(() => EditorOps.props[tx.key] || "") }
        }
    }
    component Seg: RowLayout {          // icon/text segmented buttons for an int key
        id: seg
        property string label
        property string key
        property var options: []
        property var values: null
        Layout.fillWidth: true
        spacing: 1
        Lbl { text: seg.label; visible: seg.label.length > 0 }
        Repeater {
            model: seg.options
            Button {
                required property int index
                required property string modelData
                Layout.fillWidth: true
                implicitHeight: 24
                text: modelData
                font.pixelSize: Theme.tiny
                readonly property var val: seg.values ? seg.values[index] : index
                highlighted: EditorOps.props[seg.key] === val
                background: Rectangle { color: parent.highlighted ? Theme.controlPressed : parent.hovered ? Theme.controlHover : Theme.control; radius: 3 }
                onClicked: EditorOps.setProp(seg.key, val)
            }
        }
    }
    component Toggle: Button {          // B / I / U style toggle
        property string key
        implicitWidth: 30; implicitHeight: 24
        font.pixelSize: Theme.small
        checked: !!EditorOps.props[key]
        background: Rectangle { color: parent.checked ? Theme.controlPressed : parent.hovered ? Theme.controlHover : Theme.control; radius: 3 }
        onClicked: EditorOps.setProp(key, !EditorOps.props[key])
    }
    component ShadowSec: Sec {
        id: ss
        property string pre
        checkable: true; checkKey: pre + "enable"
        Clr { label: qsTr("Color"); key: ss.pre + "color" }
        Num { label: qsTr("Opacity"); key: ss.pre + "opacity"; factor: 100; from: 0; to: 100; suffix: "%" }
        Num { label: qsTr("Angle"); key: ss.pre + "angle"; from: 0; to: 360; suffix: "°" }
        Num { label: qsTr("Offset"); key: ss.pre + "offset"; from: 0; to: 500 }
        Num { label: qsTr("Radius"); key: ss.pre + "radius"; from: 0; to: 500 }
    }
    component EffectRows: ColumnLayout {
        id: er
        property string pre
        Layout.fillWidth: true
        Combo { label: qsTr("Effect"); key: er.pre + "effect"; options: Transitions.types.map(t => t.name); values: Transitions.types.map(t => t.type) }
        Combo { label: qsTr("Direction"); key: er.pre + "direction"; visible: !!EditorOps.props[er.pre + "direction"]
                options: [qsTr("Left"), qsTr("Right"), qsTr("Up"), qsTr("Down"), qsTr("Top Left"), qsTr("Top Right"), qsTr("Bottom Left"), qsTr("Bottom Right")]
                values: ["left", "right", "up", "down", "topLeft", "topRight", "bottomLeft", "bottomRight"] }
    }
    component BuildSec: Sec {
        id: bs
        property string pre
        checkable: true; checkKey: pre + "enable"
        EffectRows { pre: bs.pre }
        Num { label: qsTr("Duration"); key: bs.pre + "duration"; decimals: 2; step: 0.1; from: 0; to: 60; suffix: " s" }
        Combo { label: qsTr("Start"); key: bs.pre + "start"; options: [qsTr("On Click"), qsTr("With Previous"), qsTr("After Previous"), qsTr("After Transition")] }
        Num { label: qsTr("Delay"); key: bs.pre + "delay"; decimals: 2; step: 0.1; from: 0; to: 600; suffix: " s" }
    }
    component TransSec: Sec {
        id: ts
        property string pre
        checkable: true; checkKey: pre + "enable"
        EffectRows { pre: ts.pre }
        Num { label: qsTr("Duration"); key: ts.pre + "duration"; decimals: 2; step: 0.1; from: 0; to: 60; suffix: " s" }
    }

    // ---------------------------------------------------------------- tabs
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 34
            color: Theme.toolbar
            Row {
                anchors.centerIn: parent
                spacing: 2
                Repeater {
                    model: insp.hasObject ? [qsTr("Text"), qsTr("Shape"), qsTr("Build")] : [qsTr("Slide"), qsTr("Build"), qsTr("Presentation")]
                    Button {
                        required property int index
                        required property string modelData
                        text: modelData
                        font.pixelSize: Theme.small
                        implicitHeight: 24
                        readonly property bool on: (insp.hasObject ? insp.objectTab : insp.slideTab) === index
                        background: Rectangle { radius: 4; color: parent.on ? Theme.controlPressed : parent.hovered ? Theme.controlHover : Theme.control }
                        onClicked: if (insp.hasObject) insp.objectTab = index; else insp.slideTab = index
                    }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
        }
        ScrollView {
            id: scroll
            Layout.fillWidth: true; Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            StackLayout {
                width: scroll.availableWidth
                currentIndex: insp.hasObject ? insp.objectTab : 3 + insp.slideTab
                // 0 ---------------------------------------------------- Text
                ColumnLayout {
                    spacing: 0
                    Sec {
                        title: qsTr("Font")
                        RowLayout {
                            Layout.fillWidth: true
                            Lbl { text: qsTr("Family") }
                            ComboBox {
                                id: fam
                                Layout.fillWidth: true; implicitHeight: 24
                                font.pixelSize: Theme.small
                                editable: true
                                model: Qt.fontFamilies()
                                readonly property int bound: model.indexOf(EditorOps.props["font.family"] || "")
                                currentIndex: bound
                                editText: EditorOps.props["font.family"] || ""
                                onActivated: (i) => { EditorOps.setProp("font.family", model[i]); currentIndex = Qt.binding(() => fam.bound) }
                                onAccepted: EditorOps.setProp("font.family", editText)
                            }
                        }
                        Num { label: qsTr("Size"); key: "font.size"; from: 1; to: 2000; decimals: 1 }
                        RowLayout {
                            spacing: 2
                            Lbl { text: qsTr("Style") }
                            Toggle { text: "B"; key: "bold"; font.bold: true }
                            Toggle { text: "I"; key: "italic"; font.italic: true }
                            Toggle { text: "U"; key: "underline"; font.underline: true }
                            Toggle { text: "S"; key: "strike"; font.strikeout: true }
                        }
                        Combo { label: qsTr("Capitalize"); key: "caps"; options: [qsTr("None"), qsTr("All Caps"), qsTr("Small Caps"), qsTr("Title Case"), qsTr("Start Case")] }
                        Num { label: qsTr("Character"); key: "kerning"; decimals: 1; step: 0.5 }
                        Seg { label: qsTr("Baseline"); key: "superscript"; options: [qsTr("Normal"), "X²", "X₂"]; values: [0, 1, -1] }
                        Combo { label: qsTr("Ligatures"); key: "ligature"; options: [qsTr("Default"), qsTr("None")] }
                    }
                    Sec {
                        title: qsTr("Text Color")
                        Combo { label: qsTr("Fill"); key: "tfill.type"; options: [qsTr("Color"), qsTr("Gradient"), qsTr("Text Cut Out"), qsTr("Media Fill"), qsTr("Background Blur"), qsTr("Color Invert")]
                                values: ["color", "gradient", "cutout", "media", "blur", "invert"] }
                        Clr { label: qsTr("Color"); key: "color"; visible: EditorOps.props["tfill.type"] === "color" }
                        Clr { label: qsTr("Start"); key: "tgrad.c0"; visible: EditorOps.props["tfill.type"] === "gradient" }
                        Clr { label: qsTr("End"); key: "tgrad.c1"; visible: EditorOps.props["tfill.type"] === "gradient" }
                        Num { label: qsTr("Angle"); key: "tgrad.angle"; visible: EditorOps.props["tfill.type"] === "gradient"; suffix: "°" }
                        Chk { text: qsTr("Stretch to document bounds"); key: "tgrad.stretch"; visible: EditorOps.props["tfill.type"] === "gradient" }
                    }
                    Sec {
                        title: qsTr("Highlight")
                        Clr { label: qsTr("Color"); key: "highlight" }
                        Button { text: qsTr("None"); font.pixelSize: Theme.small; implicitHeight: 22; onClicked: EditorOps.setProp("highlight", "transparent") }
                    }
                    Sec {
                        title: qsTr("Underline / Strikethrough"); open: false
                        Combo { label: qsTr("Underline"); key: "ul.style"; options: [qsTr("None"), qsTr("Single"), qsTr("Thick"), qsTr("Double")] }
                        Combo { label: qsTr("Pattern"); key: "ul.pattern"; options: [qsTr("Solid"), qsTr("Dot"), qsTr("Dash"), qsTr("Dash-Dot"), qsTr("Dash-Dot-Dot")] }
                        Chk { text: qsTr("By word"); key: "ul.byWord" }
                        Clr { label: qsTr("Color"); key: "ul.color" }
                        Combo { label: qsTr("Strike"); key: "st.style"; options: [qsTr("None"), qsTr("Single"), qsTr("Thick"), qsTr("Double")] }
                        Combo { label: qsTr("Pattern"); key: "st.pattern"; options: [qsTr("Solid"), qsTr("Dot"), qsTr("Dash"), qsTr("Dash-Dot"), qsTr("Dash-Dot-Dot")] }
                        Clr { label: qsTr("Color"); key: "st.color" }
                    }
                    Sec {
                        title: qsTr("Alignment")
                        Seg { label: qsTr("Horizontal"); key: "align"; options: [qsTr("Left"), qsTr("Center"), qsTr("Right"), qsTr("Justify")] }
                        Seg { label: qsTr("Vertical"); key: "valign"; options: [qsTr("Top"), qsTr("Middle"), qsTr("Bottom")] }
                    }
                    Sec {
                        title: qsTr("Text Scaling")
                        Combo { key: "scale"; options: [qsTr("None"), qsTr("Adjust Container Height"), qsTr("Scale Text Down"), qsTr("Scale Text Up"), qsTr("Scale Text Up/Down")] }
                    }
                    Sec {
                        title: qsTr("Margins")
                        GridLayout {
                            columns: 2; Layout.fillWidth: true; columnSpacing: 6
                            Num { label: qsTr("Left"); key: "ml"; from: 0 }
                            Num { label: qsTr("Right"); key: "mr"; from: 0 }
                            Num { label: qsTr("Top"); key: "mt"; from: 0 }
                            Num { label: qsTr("Bottom"); key: "mb"; from: 0 }
                        }
                    }
                    Sec {
                        title: qsTr("Line / Paragraph"); open: false
                        Num { label: qsTr("Line height"); key: "lineMult"; decimals: 2; step: 0.05; from: 0.1; to: 10; suffix: "×" }
                        Num { label: qsTr("Line spacing"); key: "lineSpacing"; decimals: 1 }
                        Num { label: qsTr("Min height"); key: "minLine"; from: 0 }
                        Num { label: qsTr("Max height"); key: "maxLine"; from: 0 }
                        Num { label: qsTr("Before"); key: "spaceBefore"; from: 0 }
                        Num { label: qsTr("After"); key: "spaceAfter"; from: 0 }
                        Num { label: qsTr("First line"); key: "firstIndent" }
                        Num { label: qsTr("Head indent"); key: "headIndent"; from: 0 }
                        Num { label: qsTr("Tail indent"); key: "tailIndent"; from: 0 }
                        Num { label: qsTr("Tab interval"); key: "tabInterval"; from: 0 }
                    }
                    Sec {
                        title: qsTr("List"); open: false; checkable: true; checkKey: "list.enable"
                        Combo { label: qsTr("Type"); key: "list.type"; options: [qsTr("Box"), qsTr("Check"), qsTr("Circle"), qsTr("Diamond"), qsTr("Disc"), qsTr("Hyphen"), qsTr("Square"),
                                                                              qsTr("Decimal"), qsTr("Lower Alpha"), qsTr("Upper Alpha"), qsTr("Lower Roman"), qsTr("Upper Roman")] }
                        Txt { label: qsTr("Prefix"); key: "list.prefix" }
                        Txt { label: qsTr("Suffix"); key: "list.suffix" }
                        Num { label: qsTr("Start at"); key: "list.start"; from: 0 }
                    }
                    Sec {
                        title: qsTr("Stroke"); checkable: true; checkKey: "tstroke.enable"
                        Num { label: qsTr("Width"); key: "tstroke.width"; decimals: 1; step: 0.5; from: 0; to: 100 }
                        Clr { label: qsTr("Color"); key: "tstroke.color" }
                    }
                    ShadowSec { title: qsTr("Shadow"); pre: "tshadow." }
                    Sec {
                        title: qsTr("Line Transform"); open: false
                        Combo { key: "transform"; options: [qsTr("None"), qsTr("Single Line"), qsTr("One Word Per Line"), qsTr("One Character Per Line"), qsTr("Replace Line Returns")] }
                        Txt { label: qsTr("Delimiter"); key: "delim"; visible: EditorOps.props.transform === 4 }
                    }
                    Sec {
                        title: qsTr("Line Background"); open: false; checkable: true; checkKey: "lmask.enable"
                        Combo { label: qsTr("Style"); key: "lmask.style"; options: [qsTr("Full Width"), qsTr("Line Width"), qsTr("Max Line Width")] }
                        Num { label: qsTr("Height"); key: "lmask.height" }
                        Num { label: qsTr("Vertical"); key: "lmask.vertical" }
                        Num { label: qsTr("Width"); key: "lmask.width" }
                        Num { label: qsTr("Horizontal"); key: "lmask.horizontal" }
                    }
                    Sec {
                        title: qsTr("Scrolling"); open: false; checkable: true; checkKey: "scroll.enable"
                        Seg { label: qsTr("Direction"); key: "scroll.dir"; options: ["←", "→", "↑", "↓"] }
                        Combo { label: qsTr("Start"); key: "scroll.offscreen"; options: [qsTr("Automatic"), qsTr("Off-Screen")]; values: [false, true] }
                        Num { label: qsTr("Speed"); key: "scroll.rate"; decimals: 2; step: 0.05; from: 0; to: 10 }
                        Num { label: qsTr("Feather L"); key: "scroll.fadeL"; decimals: 2; step: 0.05; from: 0; to: 1 }
                        Num { label: qsTr("Feather R"); key: "scroll.fadeR"; decimals: 2; step: 0.05; from: 0; to: 1 }
                        Chk { text: qsTr("Repeat"); key: "scroll.repeat" }
                        Num { label: qsTr("Distance"); key: "scroll.distance"; from: 0 }
                    }
                    Sec {
                        title: qsTr("Ticker"); visible: (EditorOps.props.ticker || "").length > 0
                        Txt { label: qsTr("Text"); key: "ticker" }
                    }
                    Sec {
                        title: qsTr("Linked Text"); open: !!EditorOps.props.link
                        Combo { label: qsTr("Shows"); key: "link"; values: [""].concat(insp.linkKinds.map(k => k.kind)); options: [qsTr("Its own text")].concat(insp.linkKinds.map(k => k.name)) }
                        Combo { label: qsTr("Timer"); key: "link.timer"; visible: EditorOps.props.link === "timer"; values: Timers.list.map(t => t.name); options: values }
                        Txt { label: qsTr("Format"); key: "link.format"; visible: EditorOps.props.link === "clock"; placeholder: "h:mm a" }
                        Combo { label: qsTr("Object"); key: "link.element"; visible: EditorOps.props.link === "elementText"; values: EditorOps.elements.map(e => e.name); options: values }
                        Combo { label: qsTr("Text"); key: "link.transform"; visible: EditorOps.props.link === "elementText"; options: [qsTr("As it is"), qsTr("Without line returns"), qsTr("One word per line"), qsTr("One character per line")] }
                        Txt { label: qsTr("File"); key: "link.file"; visible: EditorOps.props.link === "fileFeed"; placeholder: qsTr("Path of a text file") }
                    }
                    Sec {
                        title: qsTr("Chords"); open: false; checkable: true; checkKey: "chord.enable"
                        Txt { label: qsTr("Chord"); key: "chord"; enabled: EditorOps.editingIndex >= 0; placeholder: enabled ? qsTr("At the cursor, e.g. Am7") : qsTr("Double-click the text first") }
                        Combo { label: qsTr("Notation"); key: "chord.notation"; options: [qsTr("Chords"), qsTr("Numbers"), qsTr("Numerals"), qsTr("Do-Re-Mi")] }
                        Clr { label: qsTr("Color"); key: "chord.color" }
                    }
                    Item { Layout.preferredHeight: 20 }
                }
                // 1 ---------------------------------------------------- Shape
                ColumnLayout {
                    spacing: 0
                    Sec {
                        title: qsTr("Object")
                        Txt { label: qsTr("Name"); key: "name" }
                        RowLayout { Chk { text: qsTr("Locked"); key: "locked" } Chk { text: qsTr("Hidden"); key: "hidden" } }
                    }
                    Sec {
                        id: visSec
                        title: qsTr("Visibility"); open: conditions.length > 0
                        readonly property var conditions: EditorOps.props.vis || []
                        function change(i, key, v) { const l = conditions.map(c => Object.assign({}, c)); if (v === undefined) l.splice(i, 1); else l[i][key] = v; EditorOps.setProp("vis", l) }
                        Combo { label: qsTr("Show when"); key: "vis.mode"; visible: visSec.conditions.length > 1; options: [qsTr("All are true"), qsTr("Any is true"), qsTr("None is true")] }
                        Repeater {
                            model: visSec.conditions.length
                            ColumnLayout {
                                id: condRow
                                required property int index
                                readonly property var c: visSec.conditions[index] || ({ type: 10, target: "" })
                                readonly property var targets: c.type < 20 ? EditorOps.elements.map(e => e.name) : c.type < 30 ? Timers.list.map(t => t.name) : c.type >= 60 ? ["0", "1", "2", "3"] : []
                                Layout.fillWidth: true
                                RowLayout {
                                    ComboBox {
                                        Layout.fillWidth: true; implicitHeight: 24; font.pixelSize: Theme.small
                                        model: insp.conditionTypes; textRole: "name"
                                        currentIndex: insp.conditionTypes.findIndex(t => t.type === condRow.c.type)
                                        onActivated: (i) => visSec.change(condRow.index, "type", insp.conditionTypes[i].type)
                                    }
                                    Button { text: "−"; implicitWidth: 24; implicitHeight: 24; onClicked: visSec.change(condRow.index) }
                                }
                                ComboBox {
                                    visible: condRow.targets.length > 0
                                    Layout.fillWidth: true; Layout.rightMargin: 29; implicitHeight: 24; font.pixelSize: Theme.small
                                    model: condRow.targets
                                    currentIndex: condRow.targets.indexOf(condRow.c.target)
                                    onActivated: (i) => visSec.change(condRow.index, "target", condRow.targets[i])
                                }
                            }
                        }
                        Button { text: qsTr("Add Condition"); font.pixelSize: Theme.small; implicitHeight: 22
                                 onClicked: EditorOps.setProp("vis", visSec.conditions.concat([{ type: 10, target: (EditorOps.elements[0] || {}).name || "" }])) }
                    }
                    Sec {
                        title: qsTr("Geometry")
                        GridLayout {
                            columns: 2; Layout.fillWidth: true; columnSpacing: 6
                            Num { label: "X"; key: "x"; decimals: 0 }
                            Num { label: "Y"; key: "y"; decimals: 0 }
                            Num { label: "W"; key: "w"; from: 1 }
                            Num { label: "H"; key: "h"; from: 1 }
                        }
                        Chk { text: qsTr("Lock aspect ratio"); key: "aspectLock" }
                        Num { label: qsTr("Rotation"); key: "rotation"; from: -360; to: 360; decimals: 1; suffix: "°" }
                        Combo { label: qsTr("Flip"); key: "flip"; options: [qsTr("None"), qsTr("Vertical"), qsTr("Horizontal"), qsTr("Both")] }
                        Num { label: qsTr("Opacity"); key: "opacity"; factor: 100; from: 0; to: 100; suffix: "%" }
                        Combo { label: qsTr("Shape"); key: "shape"
                                options: [qsTr("Rectangle"), qsTr("Rounded Rectangle"), qsTr("Ellipse"), qsTr("Isosceles Triangle"), qsTr("Right Triangle"), qsTr("Rhombus"),
                                          qsTr("Star"), qsTr("Polygon"), qsTr("Right Arrow"), qsTr("Double Arrow"), qsTr("Custom")]
                                values: [1, 11, 2, 3, 4, 5, 6, 7, 9, 10, 8] }
                        Num { label: qsTr("Roundness"); key: "roundness"; decimals: 2; step: 0.05; from: 0; to: 500; visible: EditorOps.props.shape === 11 }
                        Num { label: qsTr("Sides"); key: "sides"; from: 3; to: 64; visible: EditorOps.props.shape === 7 }
                        Num { label: qsTr("Points"); key: "points"; from: 3; to: 64; visible: EditorOps.props.shape === 6 }
                        Num { label: qsTr("Inner radius"); key: "inner"; decimals: 2; step: 0.05; from: 0.05; to: 1; visible: EditorOps.props.shape === 6 }
                    }
                    Sec {
                        title: qsTr("Fill"); checkable: true; checkKey: "fill.enable"
                        Combo { label: qsTr("Type"); key: "fill.type"; options: [qsTr("Color"), qsTr("Gradient"), qsTr("Media"), qsTr("Background Blur"), qsTr("Color Invert")]
                                values: ["color", "gradient", "media", "blur", "invert"] }
                        Clr { label: qsTr("Color"); key: "fill.color"; visible: EditorOps.props["fill.type"] === "color" }
                        ColumnLayout {
                            visible: EditorOps.props["fill.type"] === "gradient"
                            Layout.fillWidth: true
                            Combo { label: qsTr("Gradient"); key: "grad.type"; options: [qsTr("Linear"), qsTr("Radial"), qsTr("Angle")] }
                            Repeater {
                                model: EditorOps.props["grad.count"] || 2
                                RowLayout {
                                    required property int index
                                    Layout.fillWidth: true
                                    Clr { label: qsTr("Stop %1").arg(index + 1); key: "grad.s" + index; Layout.fillWidth: false }
                                    Num { key: "grad.p" + index; decimals: 2; step: 0.05; from: 0; to: 1 }
                                    ToolButton { text: "\u2212"; implicitWidth: 24; implicitHeight: 24; enabled: index > 0 && index < (EditorOps.props["grad.count"] || 2) - 1; onClicked: EditorOps.setProp("grad.remove", index) }
                                }
                            }
                            Button { text: qsTr("Add Stop"); onClicked: EditorOps.setProp("grad.add", true) }
                            Num { label: qsTr("Angle"); key: "grad.angle"; suffix: "°" }
                            Num { label: qsTr("Length"); key: "grad.length"; decimals: 2; step: 0.05; from: 0 }
                        }
                        ColumnLayout {
                            visible: EditorOps.props["fill.type"] === "blur"
                            Layout.fillWidth: true
                            Num { label: qsTr("Blur"); key: "blur.amount"; decimals: 2; step: 0.05; from: 0; to: 1 }
                            Num { label: qsTr("Saturation"); key: "blur.saturation"; decimals: 2; step: 0.05; from: 0; to: 2 }
                        }
                        // Media inspector subset (SPEC §3.6) for media fills
                        ColumnLayout {
                            visible: EditorOps.props["fill.type"] === "media"
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                Lbl { text: qsTr("File") }
                                Text { Layout.fillWidth: true; elide: Text.ElideMiddle; color: Theme.text; font.pixelSize: Theme.small
                                       text: EditorOps.props["media.kind"] === "web" ? EditorOps.props["media.web"] : EditorOps.props["media.kind"] === "liveVideo"
                                             ? qsTr("Video Input %1").arg((EditorOps.props["media.input"] || 0) + 1) : (EditorOps.props["media.file"] || qsTr("None")).split("/").pop() }
                                Button { text: qsTr("Choose…"); font.pixelSize: Theme.small; implicitHeight: 22; onClicked: insp.openMediaFile() }
                            }
                            Txt { label: qsTr("URL"); key: "media.web"; visible: EditorOps.props["media.kind"] === "web" }
                            Num { label: qsTr("Input"); key: "media.input"; visible: EditorOps.props["media.kind"] === "liveVideo"; from: 0; to: 15 }
                            Combo { label: qsTr("Scaling"); key: "media.scale"; options: [qsTr("Fit"), qsTr("Fill"), qsTr("Stretch"), qsTr("Custom")] }
                            Chk { text: qsTr("Scale + Blur background"); key: "media.blur" }
                            Combo { label: qsTr("Alignment"); key: "media.align"
                                    options: [qsTr("Top Left"), qsTr("Top Center"), qsTr("Top Right"), qsTr("Middle Left"), qsTr("Middle Center"), qsTr("Middle Right"), qsTr("Bottom Left"), qsTr("Bottom Center"), qsTr("Bottom Right")]
                                    values: [1, 2, 3, 8, 0, 4, 7, 6, 5] }
                            Combo { label: qsTr("Rotation"); key: "media.rotation"; options: ["0°", "90°", "180°", "270°"]; values: [0, 90, 180, 270] }
                            RowLayout { Chk { text: qsTr("Flip H"); key: "media.flipH" } Chk { text: qsTr("Flip V"); key: "media.flipV" } }
                            Chk { text: qsTr("Invert alpha"); key: "media.invert" }
                            Chk { text: qsTr("Crop"); key: "media.crop" }
                            GridLayout {
                                visible: !!EditorOps.props["media.crop"]
                                columns: 2; Layout.fillWidth: true; columnSpacing: 6
                                Num { label: qsTr("Left"); key: "media.cropL"; from: 0 }
                                Num { label: qsTr("Right"); key: "media.cropR"; from: 0 }
                                Num { label: qsTr("Top"); key: "media.cropT"; from: 0 }
                                Num { label: qsTr("Bottom"); key: "media.cropB"; from: 0 }
                            }
                        }
                    }
                    Sec {
                        title: qsTr("Stroke"); checkable: true; checkKey: "stroke.enable"
                        Combo { label: qsTr("Style"); key: "stroke.style"; options: [qsTr("Solid"), qsTr("Square Dash"), qsTr("Short Dash"), qsTr("Long Dash")] }
                        Num { label: qsTr("Width"); key: "stroke.width"; decimals: 1; from: 0; to: 500 }
                        Clr { label: qsTr("Color"); key: "stroke.color" }
                    }
                    ShadowSec { title: qsTr("Shadow"); pre: "shadow." }
                    Sec {
                        title: qsTr("Feather"); checkable: true; checkKey: "feather.enable"
                        Combo { label: qsTr("Style"); key: "feather.style"; options: [qsTr("Inside"), qsTr("Center"), qsTr("Outside")] }
                        Num { label: qsTr("Radius"); key: "feather.radius"; decimals: 2; step: 0.05; from: 0; to: 500 }   // up to 1 = share of the shorter side
                    }
                    Item { Layout.preferredHeight: 20 }
                }
                // 2 ---------------------------------------------------- Build (object)
                ColumnLayout {
                    spacing: 0
                    BuildSec { title: qsTr("Build In"); pre: "buildIn." }
                    BuildSec { title: qsTr("Build Out"); pre: "buildOut." }
                    Sec {
                        title: qsTr("Delivery")
                        Combo { key: "reveal"; options: [qsTr("All At Once"), qsTr("By Bullet"), qsTr("Underline")] }
                        Num { label: qsTr("Reveal from"); key: "revealFrom"; from: 0; visible: (EditorOps.props.reveal || 0) > 0 }
                    }
                    BuildOrder {}
                    Item { Layout.preferredHeight: 20 }
                }
                // 3 ---------------------------------------------------- Slide
                ColumnLayout {
                    spacing: 0
                    Sec {
                        title: qsTr("Background"); checkable: true; checkKey: "slide.bg.enable"
                        Clr { label: qsTr("Color"); key: "slide.bg.color" }
                    }
                    Sec {
                        title: qsTr("Size")
                        GridLayout {
                            columns: 2; Layout.fillWidth: true; columnSpacing: 6
                            Num { label: "W"; key: "slide.w"; from: 16; to: 16384 }
                            Num { label: "H"; key: "slide.h"; from: 16; to: 16384 }
                        }
                    }
                    Sec {
                        title: qsTr("Label")
                        Txt { key: "slide.label"; placeholder: qsTr("Slide label") }
                    }
                    Sec {
                        title: qsTr("Alignment Guides")
                        Repeater {
                            model: EditorOps.props["slide.guides"] || []
                            RowLayout {
                                required property int index
                                required property var modelData
                                Layout.fillWidth: true
                                Text { Layout.fillWidth: true; color: Theme.text; font.pixelSize: Theme.small
                                       text: (modelData.vertical ? qsTr("Vertical") : qsTr("Horizontal")) + "  " + Math.round(modelData.location) }
                                Button { text: "−"; implicitWidth: 24; implicitHeight: 20; onClicked: EditorOps.removeGuide(index) }
                            }
                        }
                        RowLayout {
                            Button { text: qsTr("+ Vertical"); font.pixelSize: Theme.small; implicitHeight: 22; onClicked: EditorOps.addGuide(true, (EditorOps.props["slide.w"] || 1920) / 2) }
                            Button { text: qsTr("+ Horizontal"); font.pixelSize: Theme.small; implicitHeight: 22; onClicked: EditorOps.addGuide(false, (EditorOps.props["slide.h"] || 1080) / 2) }
                        }
                    }
                    Item { Layout.preferredHeight: 20 }
                }
                // 4 ---------------------------------------------------- Build (slide)
                ColumnLayout {
                    spacing: 0
                    TransSec { title: qsTr("Slide Transition"); pre: "slide.trans." }
                    BuildOrder {}
                    Item { Layout.preferredHeight: 20 }
                }
                // 5 ---------------------------------------------------- Presentation
                ColumnLayout {
                    spacing: 0
                    Sec {
                        title: qsTr("Size")
                        ComboBox {
                            id: sizes
                            Layout.fillWidth: true; implicitHeight: 24; font.pixelSize: Theme.small
                            readonly property var presets: [[1920, 1080], [1280, 720], [3840, 2160], [1024, 768]]
                            readonly property string cur: (EditorOps.props["pres.w"] || 0) + " × " + (EditorOps.props["pres.h"] || 0)
                            model: presets.map(s => s[0] + " × " + s[1]).concat([qsTr("Custom…")])
                            currentIndex: Math.max(-1, model.indexOf(cur))
                            displayText: currentIndex < 0 ? cur : currentText
                            onActivated: (i) => {
                                if (i < presets.length) EditorOps.setProp("pres.size", Qt.size(presets[i][0], presets[i][1]))
                                else customSize.visible = true
                                currentIndex = Qt.binding(() => Math.max(-1, sizes.model.indexOf(sizes.cur)))
                            }
                        }
                        RowLayout {
                            id: customSize
                            visible: false
                            TextField { id: cw; Layout.fillWidth: true; implicitHeight: 24; text: EditorOps.props["pres.w"] || 1920; color: Theme.text; background: Rectangle { color: Theme.control; radius: 4 } }
                            Text { text: "×"; color: Theme.textDim }
                            TextField { id: ch; Layout.fillWidth: true; implicitHeight: 24; text: EditorOps.props["pres.h"] || 1080; color: Theme.text; background: Rectangle { color: Theme.control; radius: 4 } }
                            Button { text: qsTr("Set"); implicitHeight: 24; onClicked: { EditorOps.setProp("pres.size", Qt.size(Number(cw.text), Number(ch.text))); customSize.visible = false } }
                        }
                        Text {
                            visible: !Qt.application.screens.some(s => s.width * s.devicePixelRatio === EditorOps.props["pres.w"] && s.height * s.devicePixelRatio === EditorOps.props["pres.h"])
                            text: "⚠ " + qsTr("Size matches no connected screen")
                            color: Theme.warn; font.pixelSize: Theme.small
                        }
                    }
                    Sec {
                        title: qsTr("Background"); checkable: true; checkKey: "pres.bg.enable"
                        Combo { label: qsTr("Type"); key: "pres.bg.type"; options: [qsTr("Color"), qsTr("Gradient")] }
                        Clr { label: qsTr("Color"); key: "pres.bg.color"; visible: EditorOps.props["pres.bg.type"] !== 1 }
                        Clr { label: qsTr("Start"); key: "pres.bg.c0"; visible: EditorOps.props["pres.bg.type"] === 1 }
                        Clr { label: qsTr("End"); key: "pres.bg.c1"; visible: EditorOps.props["pres.bg.type"] === 1 }
                        Num { label: qsTr("Angle"); key: "pres.bg.angle"; suffix: "°"; visible: EditorOps.props["pres.bg.type"] === 1 }
                    }
                    TransSec { title: qsTr("Transition"); pre: "pres.trans." }
                    Sec {
                        title: qsTr("Info")
                        Txt { label: qsTr("Category"); key: "pres.category" }
                        Combo { label: qsTr("Destination"); key: "pres.dest"; options: [qsTr("Presentation"), qsTr("Announcements")] }
                        Combo { label: qsTr("Original key"); key: "pres.key.original"; values: insp.keyNames; options: values.map(k => k || qsTr("None")) }
                        Combo { label: qsTr("User key"); key: "pres.key.user"; values: insp.keyNames; options: values.map(k => k || qsTr("None")) }
                        Num { label: qsTr("Slide show"); key: "pres.duration"; decimals: 1; from: 0; suffix: " s" }
                        Txt { label: qsTr("Chord chart"); key: "pres.chordChart"; placeholder: qsTr("PDF / image path") }
                        Lbl { text: qsTr("Notes") }
                        TextArea {
                            id: presNotes
                            Layout.fillWidth: true; Layout.preferredHeight: 80
                            wrapMode: TextEdit.Wrap; color: Theme.text; font.pixelSize: Theme.small
                            background: Rectangle { color: Theme.control; radius: 4 }
                            text: EditorOps.props["pres.notes"] || ""
                            onEditingFinished: { EditorOps.setProp("pres.notes", text); text = Qt.binding(() => EditorOps.props["pres.notes"] || "") }
                        }
                    }
                    Sec {
                        title: qsTr("CCLI")
                        Txt { label: qsTr("Song Title"); key: "pres.ccli.title" }
                        Txt { label: qsTr("Author"); key: "pres.ccli.author" }
                        Txt { label: qsTr("Artist"); key: "pres.ccli.artist" }
                        Txt { label: qsTr("Publisher"); key: "pres.ccli.publisher" }
                        Num { label: qsTr("Year"); key: "pres.ccli.year"; from: 0; to: 9999 }
                        Num { label: qsTr("Song #"); key: "pres.ccli.number"; from: 0; to: 99999999 }
                        Txt { label: qsTr("Album"); key: "pres.ccli.album" }
                        Chk { text: qsTr("Display copyright"); key: "pres.ccli.display" }
                    }
                    Item { Layout.preferredHeight: 20 }
                }
            }
        }
    }

    component BuildOrder: Sec {
        title: qsTr("Build Order")
        Text { visible: (EditorOps.props["slide.buildOrder"] || []).length === 0; text: qsTr("No builds on this slide"); color: Theme.textDim; font.pixelSize: Theme.small }
        Repeater {
            model: EditorOps.props["slide.buildOrder"] || []
            RowLayout {
                required property int index
                required property var modelData
                Layout.fillWidth: true
                Text { text: (index + 1) + "."; color: Theme.textDim; font.pixelSize: Theme.small }
                Text { Layout.fillWidth: true; elide: Text.ElideRight; color: Theme.text; font.pixelSize: Theme.small
                       text: modelData.name + " — " + modelData.dir + (modelData.effect ? " (" + modelData.effect + ")" : "") }
                Button { text: "↑"; implicitWidth: 22; implicitHeight: 20; enabled: index > 0; onClicked: EditorOps.moveBuild(index, index - 1) }
                Button { text: "↓"; implicitWidth: 22; implicitHeight: 20; enabled: index < (EditorOps.props["slide.buildOrder"] || []).length - 1; onClicked: EditorOps.moveBuild(index, index + 1) }
            }
        }
    }
}
