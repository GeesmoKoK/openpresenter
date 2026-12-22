import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Actions attached to one slide (SPEC §4.17) and its Go To Next timer (§3.1.4).
ShowControlsWindow {
    id: win
    property string path
    property int cue: -1
    property int rev: 0
    readonly property var next: { if (rev < 0) return ({}); return cue >= 0 ? Actions.goToNext(path, cue) : ({}) }
    function saveNext() { Actions.setGoToNext(path, cue, Number(secs.text) || 0, ["next", "first", "random"][target.currentIndex], afterMedia.checked) }
    visible: false
    width: 760; height: 440
    title: qsTr("Slide Actions") + " — " + (cue + 1)
    Connections { target: DocStore; function onDocumentChanged(p) { if (p === win.path) win.rev++ } }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10
        spacing: 8
        RowLayout {
            Text { text: qsTr("Go to Next after"); color: Theme.text; font.pixelSize: Theme.small }
            ShowControlsField { id: secs; objectName: "goToNextSeconds"; implicitWidth: 60; text: win.next.seconds || 0; enabled: !afterMedia.checked; validator: DoubleValidator { bottom: 0 } onEditingFinished: win.saveNext() }
            Text { text: qsTr("seconds (0 = off)"); color: Theme.textDim; font.pixelSize: Theme.small }
            ShowControlsCombo {
                id: target
                implicitWidth: 160
                model: [qsTr("Next Slide"), qsTr("Loop to Beginning"), qsTr("Random Slide")]
                currentIndex: Math.max(0, ["next", "first", "random"].indexOf(win.next.target))
                onActivated: win.saveNext()
            }
            ShowControlsCheck { id: afterMedia; objectName: "goToNextAfterMedia"; text: qsTr("When its video or audio ends"); font.pixelSize: Theme.small; checked: !!win.next.afterMedia; onToggled: win.saveNext() }
        }
        ActionListEditor {
            Layout.fillWidth: true; Layout.fillHeight: true
            actions: { if (win.rev < 0) return []; return win.cue >= 0 ? Actions.slideActions(win.path, win.cue) : [] }
            onEdited: (l) => Actions.setSlideActions(win.path, win.cue, l)
        }
        Button { Layout.alignment: Qt.AlignRight; implicitHeight: 24; text: qsTr("Done"); onClicked: win.close() }
    }
}
