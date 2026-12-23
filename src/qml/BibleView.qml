import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import OpenPresenter

// Bible mode (SPEC §3.4): translations (left), Book ▾ / passage / keyword search (top),
// generated slides (centre, triggerable), Slide Options and the cog menu (bottom).
Rectangle {
    id: root
    color: Theme.panel
    property var opts: Object.assign({ versesPerSlide: 1, verseNumbers: true, reference: "each", translation: true, redLetters: true, secondary: [], theme: "" }, Bibles.savedOptions())
    readonly property string mainAbbreviation: (Bibles.translations[Bibles.current] || {}).abbreviation || ""
    function toggleSecondary(a) { const l = (opts.secondary || []).slice(); const i = l.indexOf(a); if (i >= 0) l.splice(i, 1); else l.push(a); setOpt("secondary", l) }
    Connections { target: Themes; function onChanged() { root.opts = Object.assign({}, root.opts, { theme: Bibles.savedOptions().theme || "" }) } }   // it may have another name
    property var results: []
    property string missing          // what was typed and is neither a passage nor in the text
    Connections { target: Bibles; function onPreviewChanged() { root.missing = "" } }
    function find(words) { results = Bibles.search(words); missing = results.length || !words.trim() ? "" : words }
    readonly property int liveVerse: App.livePath !== "" && App.livePath === Bibles.previewPath ? App.liveRow : -1
    onLiveVerseChanged: if (liveVerse >= 0) grid.positionViewAtIndex(liveVerse, GridView.Contain)

    // typing goes into the passage, not to the show (Space is the next slide there), except while a verse is live
    onVisibleChanged: if (visible && liveVerse < 0) { passage.forceActiveFocus(); passage.selectAll() }   // at once: later it would select the first letter
    Component.onCompleted: visibleChanged()
    function go(text) {
        if (!text) return
        if (Bibles.show(text, opts)) { passage.text = Bibles.reference; results = []; missing = "" }
        else find(text)   // not a reference: keyword search
    }
    function setOpt(k, v) { const o = Object.assign({}, opts); o[k] = v; opts = o; if (Bibles.reference) Bibles.show(Bibles.reference, opts) }

    SheetEdge { of: leftSheet }
    SheetEdge { of: rightSheet }
    SlidesModel { id: slides; path: Bibles.previewPath }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        // translations
        Rectangle {
            id: leftSheet
            Layout.preferredWidth: 200; Layout.fillHeight: true; color: Theme.panel
            ColumnLayout {
                anchors.fill: parent; spacing: 0
                Text { Layout.margins: 10; text: qsTr("Translations"); color: Theme.textDim; font.pixelSize: Theme.small; font.weight: Font.DemiBold }
                ListView {
                    id: transList
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                    model: Bibles.translations
                    delegate: Rectangle {
                        width: transList.width; height: Theme.rowHeight + 4
                        color: index === Bibles.current ? Theme.picked : tma.containsMouse ? Theme.panelAlt : "transparent"
                        Icon { id: bic; name: "bible"; size: 14; x: 10; anchors.verticalCenter: parent.verticalCenter; color: index === Bibles.current ? "white" : Theme.textDim }
                        Text { anchors.left: bic.right; anchors.leftMargin: 6; anchors.right: ab.left; anchors.verticalCenter: parent.verticalCenter
                               textFormat: Text.PlainText; text: modelData.name; elide: Text.ElideRight; color: index === Bibles.current ? "white" : Theme.text; font.pixelSize: Theme.body }
                        Text { id: ab; anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; textFormat: Text.PlainText; text: modelData.abbreviation; color: Theme.textDim; font.pixelSize: Theme.tiny }
                        MouseArea { id: tma; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: (m) => { Bibles.current = index; if (m.button === Qt.RightButton) { transMenu.index = index; transMenu.popup() } } }
                        // "+": also on the slides, under the main translation
                        ToolButtonPP {
                            anchors.right: ab.left; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter
                            readonly property bool on: (root.opts.secondary || []).indexOf(modelData.abbreviation) >= 0
                            visible: index !== Bibles.current && (on || tma.containsMouse || hovered)
                            iconName: on ? "check" : "plus"; showLabel: false; implicitWidth: 22; implicitHeight: 20
                            onClicked: root.toggleSecondary(modelData.abbreviation)
                            ToolTip.text: on ? qsTr("Remove from the slides") : qsTr("Add to the slides as a second translation")
                        }
                    }
                    Text { anchors.centerIn: parent; width: parent.width - 20; visible: transList.count === 0; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
                           text: qsTr("No Bibles installed.\nImport a Zefania XML, OSIS XML, USFM (files or .zip) or JSON Bible."); color: Theme.textDim; font.pixelSize: Theme.small }
                }
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: Theme.footerHeight; color: Theme.toolbar
                    RowLayout {
                        anchors.fill: parent; anchors.margins: 3
                        ToolButtonPP { iconName: "plus"; showLabel: false; implicitWidth: 26; implicitHeight: 24; onClicked: bibleFile.open(); ToolTip.text: qsTr("Import Bible…") }
                        Item { Layout.fillWidth: true }
                        ToolButtonPP { objectName: "bibleTransition"; iconName: "transition"; tint: Theme.live; showLabel: false; implicitWidth: 26; implicitHeight: 24; onClicked: Screens.openWindow("transitions:bible"); ToolTip.text: qsTr("Bible Transition: ") + Transitions.label(Bibles.transition) }
                        ToolButtonPP { objectName: "bibleCog"; iconName: "gear"; showLabel: false; implicitWidth: 26; implicitHeight: 24; enabled: !!Bibles.previewPath; onClicked: cogMenu.popup() }
                    }
                }
            }
        }
        SplitBar { Layout.fillHeight: true }
        ColumnLayout {
            id: rightSheet
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0
            // top bar
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 40; color: Theme.toolbar
                RowLayout {
                    anchors.fill: parent; anchors.margins: 6; spacing: 6
                    Button { implicitHeight: 28; text: qsTr("Book ▾"); onClicked: bookMenu.popup() }
                    TextField {
                        id: passage
                        objectName: "biblePassage"
                        Layout.preferredWidth: 260
                        placeholderText: qsTr("Passage (e.g. John 3:16-18, Juan 3 16 18)")
                        color: Theme.text; background: Rectangle { color: Theme.field }
                        onAccepted: root.go(text)
                    }
                    ToolButtonPP { iconName: "begin"; showLabel: false; implicitWidth: 30; implicitHeight: 28; enabled: !!Bibles.reference; onClicked: { Bibles.step("", -1); passage.text = Bibles.reference } ToolTip.text: qsTr("Previous Verse") }
                    ToolButtonPP { iconName: "end"; showLabel: false; implicitWidth: 30; implicitHeight: 28; enabled: !!Bibles.reference; onClicked: { Bibles.step("", 1); passage.text = Bibles.reference } ToolTip.text: qsTr("Next Verse") }
                    Item { Layout.fillWidth: true }
                    Button { implicitHeight: 28; text: qsTr("Options ▾"); onClicked: optionsPopup.open() }
                    TextField {
                        Layout.preferredWidth: 200
                        placeholderText: qsTr("Search words")
                        color: Theme.text; background: Rectangle { color: Theme.field }
                        onAccepted: root.find(text)
                    }
                }
            }
            Text {
                objectName: "bibleMissing"
                visible: root.missing !== ""
                Layout.fillWidth: true; Layout.margins: 10; Layout.bottomMargin: 0
                textFormat: Text.PlainText; elide: Text.ElideRight
                text: Bibles.reference ? qsTr("“%1” was not found. These slides are still %2.").arg(root.missing).arg(Bibles.reference) : qsTr("“%1” was not found.").arg(root.missing)
                color: Theme.live; font.pixelSize: Theme.body
            }
            // keyword results or generated slides
            ListView {
                id: resultList
                visible: root.results.length > 0
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                model: root.results
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    width: resultList.width; height: rt.implicitHeight + 12
                    color: rma.containsMouse ? Theme.panelAlt : "transparent"
                    Text { id: rt; x: 12; y: 6; width: parent.width - 24; wrapMode: Text.Wrap; textFormat: Text.StyledText
                           text: "<b>" + Theme.plain(modelData.reference) + "</b>  " + Theme.plain(modelData.text); color: Theme.text; font.pixelSize: Theme.body }
                    MouseArea { id: rma; anchors.fill: parent; hoverEnabled: true; onClicked: root.go(modelData.reference) }
                }
            }
            GridView {
                id: grid
                objectName: "bibleGrid"
                visible: root.results.length === 0
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                leftMargin: 10; topMargin: 10
                model: slides
                cellWidth: Math.floor((width - 20) / 3); cellHeight: (cellWidth - 10) * 9 / 16 + 30
                ScrollBar.vertical: ScrollBar {}
                delegate: SlideTile {
                    width: grid.cellWidth - 10; height: grid.cellHeight - 10
                    path: Bibles.previewPath; cue: model.cue; number: model.number
                    group: ""; groupColor: "transparent"; label: ""; labelColor: "transparent"; hotKey: ""
                    live: App.livePath === Bibles.previewPath && App.liveCue === model.cue
                    onClicked: { root.forceActiveFocus(); App.trigger(Bibles.previewPath, model.cue) }   // out of the passage field: the next key is for the show
                }
                Text { anchors.centerIn: parent; visible: grid.count === 0; text: Bibles.translations.length ? qsTr("Type a passage and press Enter") : ""; color: Theme.textDim }
            }
        }
    }

    Menu {
        id: bookMenu
        // submenus are not Items, so a Repeater cannot create them
        Instantiator {
            model: Bibles.books
            delegate: Menu {
                id: bm
                required property int index
                required property string modelData
                readonly property int chapters: { if (Bibles.current < -1 || !Bibles.translations) return 0; return Bibles.chapterCount(index) }
                title: modelData
                enabled: chapters > 0
                Repeater {
                    model: bm.chapters
                    MenuItem { text: String(index + 1); onTriggered: root.go(bm.modelData + " " + (index + 1)) }
                }
            }
            onObjectAdded: (i, o) => bookMenu.insertMenu(i, o)
            onObjectRemoved: (i, o) => bookMenu.removeMenu(o)
        }
    }
    Menu {
        id: transMenu
        property int index
        MenuItem { text: qsTr("Remove Translation"); onTriggered: if (!Bibles.removeTranslation(transMenu.index)) bibleError.open() }
    }
    Menu {
        id: cogMenu
        MenuItem { text: qsTr("Save as Presentation"); onTriggered: { const p = Bibles.saveAsPresentation(); if (p) App.selectedPath = p } }
        MenuItem { text: qsTr("Copy to Current Presentation"); enabled: !!App.selectedPath && App.selectedPath !== Bibles.previewPath
                   onTriggered: Bibles.copyToPresentation(App.selectedPath, App.liveCue >= 0 && App.livePath === App.selectedPath ? App.liveCue : -1) }
        MenuItem { text: qsTr("Save to Selected Playlist"); enabled: !!App.currentPlaylist; onTriggered: Bibles.saveToPlaylist() }
    }
    Popup {
        id: optionsPopup
        x: parent.width - width - 230; y: 40
        padding: 12
        background: Rectangle { color: Theme.panelAlt; border.color: Theme.controlHover }
        ColumnLayout {
            spacing: 6
            Label { text: qsTr("Slide Options"); font.bold: true; color: Theme.text }
            RowLayout {
                Label { text: qsTr("Verses per slide"); color: Theme.text }
                SpinBox { from: 1; to: 20; enabled: !(root.opts.secondary || []).length; value: root.opts.versesPerSlide; onValueModified: root.setOpt("versesPerSlide", value) }
            }
            CheckBox { text: qsTr("Show Verse Numbers"); checked: root.opts.verseNumbers; onToggled: root.setOpt("verseNumbers", checked) }
            CheckBox { text: qsTr("Display Translation"); checked: root.opts.translation; onToggled: root.setOpt("translation", checked) }
            CheckBox { text: qsTr("Preserve Font Color (words of Jesus in red)"); checked: root.opts.redLetters; onToggled: root.setOpt("redLetters", checked) }
            RowLayout {
                Label { text: qsTr("Theme"); color: Theme.text }
                ComboBox {
                    objectName: "bibleTheme"
                    Layout.preferredWidth: 220
                    readonly property var choices: [{ id: "", name: qsTr("None") }].concat(...Themes.themes.map(t => t.slides.map((s, i) => ({ id: t.path + "#" + i, name: t.name + " ▸ " + (s || (i + 1)) }))))
                    model: choices.map(c => c.name)
                    currentIndex: Math.max(0, choices.findIndex(c => c.id === root.opts.theme))
                    onActivated: (i) => root.setOpt("theme", choices[i].id)
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Its text boxes take the translations in order; one with “reference” in its name takes the reference")
                }
            }
            Label { text: qsTr("References"); color: Theme.textDim }
            Repeater {
                model: [{ k: "verse", t: qsTr("Verse References") }, { k: "each", t: qsTr("Passage Each") }, { k: "last", t: qsTr("Passage Last") }, { k: "none", t: qsTr("No Reference") }]
                RadioButton { text: modelData.t; checked: root.opts.reference === modelData.k; onToggled: if (checked) root.setOpt("reference", modelData.k) }
            }
            RowLayout {
                Label { text: qsTr("Import Library"); color: Theme.text }
                ComboBox { model: App.libraries; currentIndex: Math.max(0, App.libraries.indexOf(Prefs.value("bible/importLibrary", App.currentLibrary)))
                           onActivated: Prefs.setValue("bible/importLibrary", currentText) }
            }
        }
    }
    FileDialog {
        id: bibleFile
        title: qsTr("Import Bible")
        nameFilters: [qsTr("Bibles (*.xml *.osis *.json *.usfm *.sfm *.zip)")]
        fileMode: FileDialog.OpenFiles
        onAccepted: if (!Bibles.importFiles(selectedFiles.map(String))) importError.open()
    }
    Dialog {
        id: importError
        title: qsTr("Import Failed")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok
        Label { text: qsTr("At least one file is not a Bible in a format OpenPresenter reads.") }
    }
    Dialog {
        id: bibleError
        title: qsTr("Could Not Complete")
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        standardButtons: Dialog.Ok
        Label { text: qsTr("The translation could not be moved to the trash. The file was kept.") }
    }
}
