import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Arrangement strip under the presentation header (SPEC §1.4, §3.1.1): arrangement menu
// (New Arrangement, list, Arrangement Manager…), the editable group sequence, and the group
// palette whose tokens are dragged (or clicked) into the sequence.
Rectangle {
    id: root
    property var slides            // SlidesModel of the slide view
    property string path
    property int itemIndex: -1     // playlist item: the arrangement is the item's own, not the document's
    property int rev: 0
    function choose(a) {
        if (itemIndex >= 0) { App.setPlaylistItemArrangement(itemIndex, a); return }
        EditorOps.beginSlideOp(path)
        try { slides.arrangement = a } finally { EditorOps.endSlideOp() }
    }
    readonly property string arrangement: slides ? slides.arrangement : ""
    readonly property string arrangementName: {
        const a = slides ? slides.arrangements.find(x => x.uuid === arrangement) : null
        return a ? a.name : qsTr("Master")
    }
    readonly property var sequence: { if (rev < 0 || (slides && slides.count < 0)) return []; return path ? LibraryOps.arrangementGroups(path, arrangement) : [] }
    readonly property var palette: { if (rev < 0 || (slides && slides.count < 0)) return []; return path ? LibraryOps.arrangementGroups(path, "") : [] }
    implicitHeight: rows.implicitHeight + 12
    color: Theme.panelAlt

    function setSequence(ids) { LibraryOps.setArrangementGroups(path, arrangement, ids); rev++ }
    function ids() { return sequence.map(g => g.uuid) }
    function insertAt(uuid, at, from) {
        const s = ids()
        if (from >= 0) { s.splice(from, 1); if (from < at) at-- }
        s.splice(at < 0 ? s.length : at, 0, uuid)
        setSequence(s)
    }

    Rectangle {
        id: proxy
        property string uuid; property int from: -1
        property alias text: pt.text
        visible: Drag.active; z: 10
        width: pt.implicitWidth + 16; height: 24; color: Theme.select
        Drag.keys: ["group"]; Drag.hotSpot.x: 8; Drag.hotSpot.y: 12
        Text { id: pt; anchors.centerIn: parent; color: Theme.selectInk; font.pixelSize: Theme.small; font.bold: true }
    }
    component Token: Rectangle {
        id: tok
        property var group
        property int seqIndex: -1      // position in the sequence, -1 for palette tokens
        signal tapped(var mouse)
        height: 24; width: tl.implicitWidth + 16;
        color: group.color
        Text { id: tl; anchors.centerIn: parent; text: tok.group.name; textFormat: Text.PlainText; font.pixelSize: Theme.small; font.bold: true
               color: (tok.color.r * 0.299 + tok.color.g * 0.587 + tok.color.b * 0.114) > 0.6 ? "black" : "white" }
        Rectangle { visible: tdrop.containsDrag; x: -3; width: 2; height: parent.height; color: "white" }
        MouseArea {
            id: tma
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            enabled: root.arrangement !== "" || tok.seqIndex < 0
            drag.target: root.arrangement ? proxy : null; drag.smoothed: false
            onPressed: (m) => {
                const p = tma.mapToItem(root, m.x, m.y)
                proxy.x = p.x - 8; proxy.y = p.y - 12
                proxy.uuid = tok.group.uuid; proxy.from = tok.seqIndex; proxy.text = tok.group.name
            }
            onPositionChanged: if (drag.active && !proxy.Drag.active) proxy.Drag.active = true
            onReleased: { const p = proxy; if (p.Drag.active) { p.Drag.drop(); p.Drag.active = false } }   // the drop makes the groups anew, this one too
            onClicked: (m) => tok.tapped(m)
        }
        DropArea {
            id: tdrop
            anchors.fill: parent
            enabled: tok.seqIndex >= 0 && root.arrangement !== ""
            keys: ["group"]
            onDropped: (d) => root.insertAt(d.source.uuid, tok.seqIndex, d.source.from)
        }
    }

    ColumnLayout {
      id: rows
      anchors.fill: parent; anchors.margins: 6
      spacing: 6
      RowLayout {
        spacing: 8
        Button {
            implicitHeight: 28
            id: arrButton
            objectName: "arrangementBox"
            text: Theme.plain(root.arrangementName).replace(/&/g, "&&") + "  ▾"
            implicitWidth: 150
            onClicked: arrMenu.popup(arrButton, 0, arrButton.height)
        }
        // sequence
        ListView {
            id: seq
            objectName: "arrangementSequence"
            Layout.fillWidth: true; Layout.preferredHeight: 28
            orientation: ListView.Horizontal
            spacing: 4; clip: true
            model: root.sequence
            delegate: Token {
                group: modelData; seqIndex: index
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                onTapped: (m) => { if (m.button === Qt.RightButton) { tokMenu.index = index; tokMenu.popup() } }
            }
            DropArea {
                x: seq.contentWidth; width: Math.max(20, seq.width - seq.contentWidth); height: seq.height
                enabled: root.arrangement !== ""
                keys: ["group"]
                onDropped: (d) => root.insertAt(d.source.uuid, -1, d.source.from)
            }
            Text { anchors.verticalCenter: parent.verticalCenter; x: seq.contentWidth + 10; visible: root.arrangement === ""
                   text: qsTr("Master shows groups in order — create an arrangement to edit"); color: Theme.textDim; font.pixelSize: Theme.small }
        }
      }
      // palette: a row of its own, a song can have many groups
      Flow {
            objectName: "arrangementPalette"
            Layout.fillWidth: true
            visible: root.arrangement !== ""
            spacing: 4
            Repeater {
                model: root.palette
                Token { group: modelData; opacity: 0.85; onTapped: (m) => { if (m.button === Qt.LeftButton) root.insertAt(modelData.uuid, -1, -1) } }
            }
      }
    }

    Menu {
        id: arrMenu
        objectName: "arrangementMenu"
        MenuItem { text: qsTr("New Arrangement…"); enabled: !!root.path; onTriggered: { nameDlg.mode = "new"; nameField.text = qsTr("New Arrangement"); nameDlg.open() } }
        MenuSeparator {}
        MenuItem { text: qsTr("Master"); checkable: true; checked: root.arrangement === ""; onTriggered: root.choose("") }
        MenuRows {
            menu: arrMenu; before: arrEnd
            model: root.slides ? root.slides.arrangements : []
            MenuItem { text: modelData.name; checkable: true; checked: root.arrangement === modelData.uuid; onTriggered: root.choose(modelData.uuid) }
        }
        MenuSeparator { id: arrEnd }
        MenuItem { text: qsTr("Arrangement Manager…"); enabled: !!root.path; onTriggered: manager.open() }
    }
    Menu {
        id: tokMenu
        property int index
        MenuItem { text: qsTr("Remove"); onTriggered: { const s = root.ids(); s.splice(tokMenu.index, 1); root.setSequence(s) } }
        MenuItem { text: qsTr("Duplicate"); onTriggered: { const s = root.ids(); s.splice(tokMenu.index, 0, s[tokMenu.index]); root.setSequence(s) } }
    }
    Dialog {
        id: nameDlg
        property string mode; property string target
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        title: mode === "new" ? qsTr("New Arrangement") : qsTr("Rename Arrangement")
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: nameField; width: 240; onAccepted: nameDlg.accept() }
        onOpened: { nameField.selectAll(); nameField.forceActiveFocus() }
        onAccepted: {
            if (!nameField.text.trim()) return
            if (mode === "new") root.choose(LibraryOps.newArrangement(root.path, nameField.text.trim(), true))
            else LibraryOps.renameArrangement(root.path, target, nameField.text.trim())
            root.rev++
        }
    }
    Dialog {
        id: manager
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        title: qsTr("Arrangement Manager")
        standardButtons: Dialog.Close
        width: 380
        ColumnLayout {
            anchors.fill: parent
            Repeater {
                model: root.slides ? root.slides.arrangements : []
                RowLayout {
                    Label { text: modelData.name; textFormat: Text.PlainText; color: Theme.text; Layout.fillWidth: true; elide: Text.ElideRight }
                    ToolButton { text: qsTr("Rename"); onClicked: { nameDlg.mode = "rename"; nameDlg.target = modelData.uuid; nameField.text = modelData.name; nameDlg.open() } }
                    ToolButton { text: qsTr("Duplicate"); onClicked: { LibraryOps.duplicateArrangement(root.path, modelData.uuid); root.rev++ } }
                    ToolButton { text: qsTr("Delete"); onClicked: { if (root.arrangement === modelData.uuid) root.choose(""); LibraryOps.deleteArrangement(root.path, modelData.uuid); root.rev++ } }
                }
            }
            Label { visible: !root.slides || root.slides.arrangements.length === 0; text: qsTr("No arrangements yet."); color: Theme.textDim }
            Button { text: qsTr("New Arrangement…"); onClicked: { nameDlg.mode = "new"; nameField.text = qsTr("New Arrangement"); nameDlg.open() } }
        }
    }
}
