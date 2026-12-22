# Audit round 09: OpenPresenter vs ProPresenter

Date: 2026-12-23. Binary: a copy of the program as it was (`r9/openpresenter`), not rebuilt. Fixtures:
`tests/fixtures/pro7/*.pro`, test pictures made with ffmpeg. Runs used `QT_QPA_PLATFORM=offscreen`, `--screenshot`,
`--eval` with a QtTest `TestCase` for keys and clicks, and their own root and XDG folders
(`r9/run.sh <name> "<js>"`, `ROOTN=<root> CFG=<cfg>`).

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | A view shortcut leaves the keyboard in a hidden text field: Space rewrites the live lyrics, show keys are dead | functional | high |
| F2 | Ctrl+Z in Show mode undoes a change in another, unseen presentation, also the one on air | functional | high |
| F3 | Slide notes being typed are lost on Quit or on closing the window | functional | high |

No UI difference held up with a source. None is listed.

---

## F1. A view shortcut leaves the keyboard in a hidden text field

**ProPresenter.** No source needed: the live screen changes unasked and the operator is stopped.

**OpenPresenter.** View > Show/Edit/Reflow (`src/qml/MainMenu.qml`, Ctrl+S, Ctrl+E, Ctrl+R) only sets `win.mode`
(`src/qml/Main.qml`, `onModeRequested`). The `StackLayout` hides the old view, but the text field in it keeps the
active focus. `typing` is then true (`Main.qml`, `typing` / `showKeys`), so Space, PgDn, Up/Down and Enter do nothing as
show keys, and every typed character goes into the invisible field. Only the slide canvas is handled
(`EditorView.qml`, `onVisibleChanged: ... canvas.stopEditing()`).

**Reproduce.** `rf4.js`: Amazing Grace, slide 1 live. Reflow, cursor in the first block, Ctrl+S, Space.
Show mode is on screen, the slide does not advance, and the live text is now "Amazing  grace" (a second space). The
change is saved in the `.pro` file. `rf2.js`: the same with a selection in the block (made by the script's click): one
Space removed the whole first line from the audience screen and from the file (`rf2.png`). Right arrow did not advance
either. `nt3.js`: the same from the editor's slide notes: after Ctrl+S the notes field still has focus, Space is added to
it, and the notes are not saved. Controls: clicking the toolbar's Show button, or View > Show with the mouse, moves the
focus and works (`nt2.js` click, `rf3.js`).

**Why it matters.** An operator fixes a word in Reflow, presses Ctrl+S to go back and presses Space: the slide does not
advance, and each further press damages the text the congregation reads.

**Fix.** On every change of `mode`, take the focus away from the view that is hidden (give it to the main view of the new
mode). Losing focus also commits notes and inspector fields. **Test.** e2e: the Reflow steps above with key events; assert
the slide advances, the text is unchanged and `typing` is false. The same from the notes field, and assert the notes
are saved.

Not tried: the inspector fields, the Bible search field, Ctrl+E and Ctrl+R as the second shortcut (same code).

## F2. Ctrl+Z in Show mode undoes a change that is not on the operator's view

**ProPresenter.** No source needed: the live screen changes unasked and work is lost without a sign. No page was found
on how ProPresenter limits undo.

**OpenPresenter.** There is one undo stack for all documents. `EditorOps::undo` (`src/app/editorops.cpp`, `undo()`)
takes the newest snapshot whatever its path. Show mode calls it directly (`src/qml/SlideGrid.qml`, `command("undo")`).
Nothing shows which presentation was changed.

**Reproduce.** `ud.js`: format all slides of Amazing Grace (font size 50), send slide 1 live, select It Is Well, press
Ctrl+Z. Amazing Grace, still on air, goes back to size 84. The view of It Is Well does not change.

**Why it matters.** The operator presses Ctrl+Z to take back something on the song in view (where nothing was changed
yet) and silently reverts the preparation of another song, possibly the one on the screens. Redo brings it back only if
they know what happened.

**Fix.** In Show and Reflow, undo and redo only snapshots of the presentation in view (keep the others on the stack), or
first switch the view to the presentation concerned and do nothing else on that press. **Test.** e2e: the steps above;
assert Amazing Grace is unchanged after Ctrl+Z on It Is Well, and reverts when it is selected again.

## F3. Notes being typed are lost on Quit

**ProPresenter.** No source needed: lost work.

**OpenPresenter.** The notes field saves only on `onEditingFinished` (`src/qml/EditorView.qml`, `editorNotes`). Quit and
closing the main window do not take the focus away first (`src/qml/Main.qml`, `onClosing`). The `aboutToQuit` handler
(`src/app/editorops.cpp`, constructor) commits canvas text and pending saves only.

**Reproduce.** `nt_*.js`: Edit mode, type in "Slide notes", then Ctrl+Q, or close the window. In both cases the text is
not in the `.pro` file afterwards. Control: clicking the toolbar's Show button first saves it.

**Why it matters.** Notes for the speaker or the band, typed last before closing, are gone next Sunday.

**Fix.** Before quitting, commit the focused field (for example `forceActiveFocus()` on the window content in
`onClosing` and before `Qt.quit()`). **Test.** e2e: type notes, Ctrl+Q, load the file, assert the notes.
By code reading only, presentation notes (`EditorInspector.qml`, `pres.notes`) and other fields that save on
`onEditingFinished` (message text, names) behave the same.

---

## Covered without a finding to report
- **Run in the app:** new theme (three slides), theme on a whole song, another theme slide on one slide, undo and redo of
  both; Quick Edit with Ctrl+Q while the window is open (the text is saved); playlist with header, arrangement, media item
  and placeholder exported and imported into an empty root (all items, arrangement and both pictures found); bundle and
  text export (files written; the bundle was not imported again, the text was not re-imported); 500 presentations and a
  playlist of 100 items (start, selection, Next are quick); a blank stage layout with eight objects, assigned and opened
  in the Stage Editor; demo message and prop shown over a live slide.
- **Read in code only:** theme apply, editor align / arrange / nudge / snapping, Quick Search cache, save timing of
  stage, show controls and editor documents.
- **Not covered:** changing a theme's design after applying it and applying it again; editor multi-object work by mouse
  in the running app; macros, timers and calendar run together in one show; stage layout changed while live, seen on an
  output; reopening after a killed process; real displays and a real desktop's focus handling.

## Side notes (not counted)
- In a long playlist the sidebar does not scroll to the item that Next moves to (`fl.js`: item 18 live, list still at the
  top). The slide view does follow. No source was found for what ProPresenter does.
- A row of a long sidebar list draws its icon over the footer's + button (`big2.png`).
- All new stage objects appear on the same spot (the vendor article says it also adds to the centre).
- One command of this audit was blocked by a safety hook (it began by deleting old scratch folders). It was run again
  without the delete, with new folder names.

## Repairs
All three are repaired, with tests in test_e2e.
- F1: every change of view goes through `setMode` in `Main.qml`, which first takes the keyboard away from the text field; that also saves it.
- F2: `EditorOps::undo` and `redo` take the last change of the presentation in view; the changes of others wait until they are in view again. A new change
  only drops the redo steps of its own presentation.
- F3: when the program ends, the field with the cursor loses the focus first and so is saved, also in the tool windows. New notes were also stored with a
  font size of 0; they have 12 points now.
