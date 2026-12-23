import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Quick Edit (SPEC §1.5): the texts of one slide, edited in place without leaving Show mode or triggering the slide.
// Closing the window saves, as one undo step.
ShowControlsWindow {
    id: win
    readonly property SlideRefs slides: SlideRefs { onGone: win.close() }
    readonly property string path: slides.path
    readonly property int cue: slides.cue
    property var texts: []
    readonly property real zoom: texts.length ? page.width / texts[0].slideW : 1
    readonly property real k: EditorOps.dpi / 72      // TextEdit px per slide unit
    visible: false
    width: 760; height: 500; minimumWidth: 400; minimumHeight: 300
    title: qsTr("Quick Edit") + (path ? " — " + DocStore.name(path) : "")

    function edit(p, c) {
        save()
        slides.set(p, c); texts = EditorOps.quickTexts(p, c)
        show(); raise(); requestActivate()
        if (boxes.count) boxes.itemAt(0).focusText()
    }
    function save() {
        const list = []
        for (let i = 0; i < boxes.count; ++i) { const b = boxes.itemAt(i); list.push({ uuid: texts[i].uuid, cueUuid: texts[i].cueUuid, doc: b.document, baseline: b.loaded }) }
        if (list.length) EditorOps.quickSave(path, list)
        texts = []
    }
    onVisibleChanged: if (!visible) save()
    Shortcut { sequence: "Escape"; onActivated: win.close() }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10
        spacing: 8
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            SlideView {
                id: page
                readonly property real ratio: win.texts.length ? win.texts[0].slideW / win.texts[0].slideH : 16 / 9
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height * ratio); height: width / ratio
                path: win.path; cue: win.cue; hideText: true
                clip: true
                Repeater {
                    id: boxes
                    model: win.texts
                    Item {
                        id: box
                        required property var modelData
                        property string loaded
                        readonly property alias document: te.textDocument
                        function focusText() { te.forceActiveFocus(); te.cursorPosition = te.length }
                        x: modelData.x * win.zoom; y: modelData.y * win.zoom
                        width: modelData.w * win.zoom; height: modelData.h * win.zoom
                        rotation: modelData.rotation || 0
                        Rectangle { anchors.fill: parent; color: "transparent"; border.color: te.activeFocus ? Theme.select : Theme.textDim; border.width: 1; opacity: te.activeFocus ? 1 : 0.5 }
                        TextEdit {
                            id: te
                            objectName: "quickEditText"
                            readonly property var p: box.modelData
                            x: (p.ml || 0) * win.zoom; y: (p.mt || 0) * win.zoom + shift * scale
                            property real shift: 0
                            property real fit: 1        // of a text that is scaled to its box
                            function relayout() { if (!te) return; fit = EditorOps.quickFit(textDocument, win.path, p); shift = EditorOps.textShift(textDocument) }
                            onContentHeightChanged: Qt.callLater(relayout)
                            onTextChanged: Qt.callLater(relayout)
                            width: Math.max(1, p.w - (p.ml || 0) - (p.mr || 0)) * win.k / fit
                            height: Math.max(1, p.h - (p.mt || 0) - (p.mb || 0)) * win.k / fit
                            scale: win.zoom / win.k * fit
                            transformOrigin: Item.TopLeft
                            textFormat: TextEdit.RichText
                            wrapMode: TextEdit.Wrap
                            color: "white"
                            font.family: "Arial"; font.pointSize: 72
                            selectByMouse: true
                            selectionColor: Qt.alpha(Theme.canvas, 0.45)
                            verticalAlignment: [TextEdit.AlignTop, TextEdit.AlignVCenter, TextEdit.AlignBottom][p.valign || 0]
                            Keys.onPressed: (e) => { if (e.matches(StandardKey.Paste)) { EditorOps.pasteText(textDocument, selectionStart, selectionEnd); e.accepted = true } }
                            Component.onCompleted: box.loaded = EditorOps.quickLoad(textDocument, win.path, p)
                        }
                    }
                }
                Text { anchors.centerIn: parent; visible: win.texts.length === 0; text: qsTr("This slide has no text."); color: Theme.textDim; font.pixelSize: Theme.body }
            }
        }
        RowLayout {
            Text { Layout.fillWidth: true; text: qsTr("Saved when you close this window. The slide is not triggered."); color: Theme.textDim; font.pixelSize: Theme.small; elide: Text.ElideRight }
            Button { objectName: "quickEditDone"; text: qsTr("Done"); implicitHeight: 26; onClicked: win.close() }
        }
    }
}
