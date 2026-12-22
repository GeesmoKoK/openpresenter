import QtQuick
import QtQuick.Controls
import OpenPresenter

// Editor menu (SPEC §2.7); enabled only in Edit mode. Emits commands handled by EditorView.command().
Menu {
    id: m
    title: qsTr("E&ditor")
    signal command(string c)
    Action { text: qsTr("Show Fonts"); shortcut: "Ctrl+T"; enabled: m.enabled; onTriggered: m.command("showFonts") }
    Action { text: qsTr("Bold"); shortcut: "Ctrl+B"; enabled: m.enabled; onTriggered: m.command("bold") }
    Action { text: qsTr("Italic"); shortcut: "Ctrl+I"; enabled: m.enabled; onTriggered: m.command("italic") }
    Action { text: qsTr("Underline"); shortcut: "Ctrl+U"; enabled: m.enabled; onTriggered: m.command("underline") }
    Action { text: qsTr("Bigger"); shortcut: "Ctrl+="; enabled: m.enabled; onTriggered: m.command("bigger") }
    Action { text: qsTr("Smaller"); shortcut: "Ctrl+-"; enabled: m.enabled; onTriggered: m.command("smaller") }
    Action { text: qsTr("Tighten Character Spacing"); shortcut: "Ctrl+Shift+["; enabled: m.enabled; onTriggered: m.command("tighten") }
    Action { text: qsTr("Loosen Character Spacing"); shortcut: "Ctrl+Shift+]"; enabled: m.enabled; onTriggered: m.command("loosen") }
    MenuSeparator {}
    Action { text: qsTr("Align Left"); enabled: m.enabled; onTriggered: m.command("alignTextLeft") }
    Action { text: qsTr("Center"); enabled: m.enabled; onTriggered: m.command("alignTextCenter") }
    Action { text: qsTr("Align Right"); enabled: m.enabled; onTriggered: m.command("alignTextRight") }
    Action { text: qsTr("Justify"); enabled: m.enabled; onTriggered: m.command("justify") }
    MenuSeparator {}
    Action { text: qsTr("Bring Forward"); shortcut: "Ctrl+Alt+F"; enabled: m.enabled; onTriggered: m.command("forward") }
    Action { text: qsTr("Bring to Front"); shortcut: "Ctrl+Shift+F"; enabled: m.enabled; onTriggered: m.command("front") }
    Action { text: qsTr("Send Backward"); shortcut: "Ctrl+Alt+B"; enabled: m.enabled; onTriggered: m.command("backward") }
    Action { text: qsTr("Send to Back"); shortcut: "Ctrl+Shift+B"; enabled: m.enabled; onTriggered: m.command("back") }
    MenuSeparator {}
    Action { text: qsTr("Fit Slide into Edit Window"); shortcut: "Ctrl+0"; enabled: m.enabled; onTriggered: m.command("fit") }
    Menu {
        title: qsTr("Insert")
        Action { text: qsTr("Text"); onTriggered: m.command("insertText") }
        Menu {
            title: qsTr("Shape")
            Action { text: qsTr("Rectangle"); onTriggered: m.command("shape:1") }
            Action { text: qsTr("Rounded Rectangle"); onTriggered: m.command("shape:11") }
            Action { text: qsTr("Ellipse"); onTriggered: m.command("shape:2") }
            Action { text: qsTr("Isosceles Triangle"); onTriggered: m.command("shape:3") }
            Action { text: qsTr("Right Triangle"); onTriggered: m.command("shape:4") }
            Action { text: qsTr("Rhombus"); onTriggered: m.command("shape:5") }
            Action { text: qsTr("Star"); onTriggered: m.command("shape:6") }
            Action { text: qsTr("Polygon"); onTriggered: m.command("shape:7") }
            Action { text: qsTr("Right Arrow"); onTriggered: m.command("shape:9") }
            Action { text: qsTr("Double Arrow"); onTriggered: m.command("shape:10") }
        }
        Action { text: qsTr("Media…"); onTriggered: m.command("insertMedia") }
        Menu {
            title: qsTr("Video Input")
            Action { text: qsTr("Video Input 1"); onTriggered: m.command("videoInput:0") }
            Action { text: qsTr("Video Input 2"); onTriggered: m.command("videoInput:1") }
            Action { text: qsTr("Video Input 3"); onTriggered: m.command("videoInput:2") }
            Action { text: qsTr("Video Input 4"); onTriggered: m.command("videoInput:3") }
        }
        Action { text: qsTr("Web"); onTriggered: m.command("insertWeb") }
        Action { text: qsTr("Ticker"); onTriggered: m.command("insertTicker") }
    }
    Menu {
        title: qsTr("Align")
        Action { text: qsTr("Left Edges"); onTriggered: m.command("align:left") }
        Action { text: qsTr("Horizontal Centers"); onTriggered: m.command("align:hcenter") }
        Action { text: qsTr("Right Edges"); onTriggered: m.command("align:right") }
        Action { text: qsTr("Top Edges"); onTriggered: m.command("align:top") }
        Action { text: qsTr("Vertical Centers"); onTriggered: m.command("align:vcenter") }
        Action { text: qsTr("Bottom Edges"); onTriggered: m.command("align:bottom") }
        MenuSeparator {}
        Action { text: qsTr("Distribute Horizontally"); onTriggered: m.command("align:distH") }
        Action { text: qsTr("Distribute Vertically"); onTriggered: m.command("align:distV") }
    }
    Action { text: qsTr("Lock / Unlock"); enabled: m.enabled; onTriggered: m.command("lock") }
    Action { text: qsTr("Hide / Show Object"); enabled: m.enabled; onTriggered: m.command("hide") }
}
