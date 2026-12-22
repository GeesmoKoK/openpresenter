import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPresenter

// Reflow mode (SPEC §3.3): the whole presentation as one text. "[Group]" lines start a group,
// a blank line starts a new slide (Alt+Return inserts one), a line "---" is a slide without text. Edits apply after a short pause,
// reusing the existing slides so their formatting/theme survives.
Rectangle {
    id: root
    color: Theme.window
    property string path
    property bool dirty: false
    SlidesModel { id: slides; path: root.path }

    function load() { editor.text = root.path ? LibraryOps.reflowText(root.path) : ""; dirty = false }
    function apply() { if (dirty && root.path) { LibraryOps.applyReflow(root.path, editor.text); dirty = false } }
    onPathChanged: load()
    Component.onCompleted: load()
    onVisibleChanged: if (visible) load(); else apply()
    Connections {
        target: DocStore
        function onDocumentChanged(p) { if (p === root.path && !root.dirty && !editor.activeFocus) root.load() }
    }
    Timer { id: debounce; interval: 900; onTriggered: root.apply() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: Theme.headerHeight; color: Theme.toolbar
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 8
                Text { text: root.path ? DocStore.name(root.path) : qsTr("No presentation selected"); color: Theme.text; font.pixelSize: 13; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                Text { text: root.dirty ? qsTr("Editing…") : qsTr("%1 slides").arg(slides.count); color: Theme.textDim; font.pixelSize: Theme.small }
                Button { implicitHeight: 26; text: qsTr("Insert Slide Break"); enabled: !!root.path; onClicked: { editor.insert(editor.cursorPosition, "\n\n"); editor.forceActiveFocus() } ToolTip.text: "Alt+Return"; ToolTip.visible: hovered }
                Button { implicitHeight: 26; text: qsTr("Insert Empty Slide"); enabled: !!root.path; onClicked: { editor.insert(editor.cursorPosition, "\n\n---\n\n"); editor.forceActiveFocus(); root.dirty = true; debounce.restart() } ToolTip.text: qsTr("A line with --- is a slide without text"); ToolTip.visible: hovered }
                Button { implicitHeight: 26; text: qsTr("Insert Group…"); enabled: !!root.path; onClicked: groupMenu.popup() }
                Button { implicitHeight: 26; text: qsTr("Revert"); enabled: root.dirty; onClicked: { debounce.stop(); root.load() } }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
        }
        SplitView {
            Layout.fillWidth: true; Layout.fillHeight: true
            handle: Rectangle { implicitWidth: 1; color: Theme.separator }
            ScrollView {
                SplitView.fillWidth: true
                TextArea {
                    id: editor
                    objectName: "reflowEditor"
                    enabled: !!root.path
                    wrapMode: TextEdit.Wrap
                    color: Theme.text
                    selectionColor: Theme.select
                    font.family: Theme.font; font.pixelSize: 15
                    leftPadding: 24; rightPadding: 24; topPadding: 16
                    background: Rectangle { color: Theme.panel }
                    placeholderText: qsTr("[Verse 1]\nFirst line\nSecond line\n\nNext slide…")
                    onTextChanged: if (activeFocus) { root.dirty = true; debounce.restart() }
                    onActiveFocusChanged: if (!activeFocus) root.apply()
                    Keys.onPressed: (e) => {
                        if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.AltModifier)) {
                            insert(cursorPosition, "\n\n"); e.accepted = true
                        }
                    }
                }
            }
            // slide thumbnails
            Rectangle {
                SplitView.preferredWidth: thumbSize.value + 40
                SplitView.minimumWidth: 140
                color: Theme.window
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0
                    ListView {
                        id: thumbs
                        Layout.fillWidth: true; Layout.fillHeight: true
                        clip: true; spacing: 8
                        topMargin: 10; bottomMargin: 10
                        model: slides
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Item {
                            width: thumbs.width; height: tv.height + 18
                            Rectangle { x: 10; width: 4; height: tv.height; color: model.groupColor }
                            SlideView { id: tv; x: 18; width: thumbs.width - 30; height: width * 9 / 16; path: root.path; cue: model.cue }
                            Text { x: 18; y: tv.height + 2; text: model.number + (model.group ? "  " + model.group : ""); color: Theme.textDim; font.pixelSize: Theme.tiny }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: Theme.footerHeight; color: Theme.toolbar
                        Slider { id: thumbSize; anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter; implicitWidth: 110; from: 120; to: 420; value: 220 }
                    }
                }
            }
        }
    }

    Menu {
        id: groupMenu
        Repeater {
            model: Prefs.groups
            MenuItem {
                text: modelData.name
                onTriggered: {
                    const pos = editor.text.lastIndexOf("\n", editor.cursorPosition - 1) + 1
                    editor.insert(pos, "[" + modelData.name + "]\n")
                    editor.forceActiveFocus(); root.dirty = true; debounce.restart()
                }
            }
        }
    }
}
