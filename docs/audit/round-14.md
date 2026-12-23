# Audit round 14: OpenPresenter vs ProPresenter

Runs: copy of build/openpresenter, offscreen, fresh demo workspace (`r14/g.sh <name> <script.js>`). Keys sent with QtTest.

## F1 (functional). Deleting a slide in the Props Editor overwrites other props, with no undo
**ProPresenter.** No source needed: lost work.
**OpenPresenter.** The Props Editor is the whole slide editor: the navigator offers New Slide, Duplicate and Delete
(`src/qml/EditorView.qml:135`, `:174-182`). The props behind it are matched to slides by position
(`src/app/props.cpp`, `pullEdits`: cue i of the edit document goes to prop i).
**Reproduce.** `p3.js`: props "Logo" and "Lower Third", open the editor, right-click slide 1, Delete
(the script calls the same `SlideOps.deleteSlide`). Saved `Configuration/Props`, before: Logo holds the text "Logo".
After: Logo holds "Lower Third" (both props now show Lower Third). Both props stay listed. `u.js`: `EditorOps.canUndo`
is false afterwards, and reading the file after `EditorOps.undo()` still shows "Lower Third" twice.
By code only: a slide added with New Slide or Duplicate there belongs to no prop and is gone when the editor's list is rebuilt.
**Why it matters.** An operator removing "that prop" the obvious way destroys the logo or lower third of another one, live.
**Fix.** In the Props Editor make Delete remove the prop (`Props.remove`), New Slide call `Props.add`, Duplicate call
`Props.duplicate` (or hide the three). Better at the root: map by cue uuid in `pullEdits`/`rebuild`, not by index.
**Test.** Two props, delete the first slide: the second keeps its content and the first is gone, not overwritten.
**Confidence: high.**

## F2 (functional). With an announcement selected, Right steps the announcement but Left moves the song on the main screen
**ProPresenter.** Arrows are next and previous slide (vendor article 360042123293, search extract only). No source seen
for how it picks the layer; the fault here is that the two keys act on different screens.
**OpenPresenter.** `AppController::next` has a branch for a selected announcement presentation
(`src/app/appcontroller.cpp:702-705`); `AppController::previous` (just after `next`) has none and steps `m_live`.
`Main.qml:179-180` sends Left and PgUp there.
**Reproduce.** `an.js`: Amazing Grace live at its third slide (cue 2). Holy Holy Holy set as announcements and selected.
Right, Right: the announcement advances, the song stays at cue 2. Left: the song goes to cue 1, the announcement does not move.
**Why it matters.** Going back one announcement during the sermon or a song changes the words in front of the congregation.
**Fix.** The same branch in `previous()`: selected is an announcement and not `m_live.path` -> `previousAnnouncement()`, return.
**Test.** The script; assert cue stays 2 and the announcement goes back one.
**Confidence: high.**

## U1 (behaviour). The keyboard is dead in the Props Editor
**ProPresenter.** Delete, Duplicate (Ctrl+D), Copy, Paste, Undo are application menu commands (vendor article
360042123293, search extract only; not confirmed for the Props Editor in particular).
**OpenPresenter.** `EditorView.keys` needs `KeyMap.mainFocused` (`src/qml/EditorView.qml:89`) and `Main.qml:51` drops
every Edit menu command when the focus is in a tool window. The Props Editor is such a window.
**Reproduce.** `p.js`: select the text box of a prop; Shift+Down, Ctrl+D, Delete: nothing changes.
Control (`p2.js`, first lines): in the main editor Shift+Down moves the box (54 -> 64) and Ctrl+D duplicates it.
By the same code, arrows, Return, Escape, Ctrl+C/V/X/A/Z are dead too; only the mouse works.
**Why it matters.** Placing a logo or lower third cannot be nudged, deleted or undone from the keyboard.
**Fix.** Let the editor's shortcuts follow its own window (`Window.active` in `keys`, instead of `KeyMap.mainFocused`),
and let the Props Editor window route the Edit commands to its `editor.command`.
**Test.** In the Props Editor, Delete removes the selected object and leaves the main window's document alone.
**Confidence: high** (run). Do F1 first: the object Delete key and the slide Delete are different things.

## Also seen, not counted
- Calendar: a date not typed as `yyyy-MM-dd HH:mm` is ignored without a word, and while it is there, edits of Name and
  Description are dropped too (`CalendarWindow.qml`, `saveInfo`). Code reading only.
- Calendar and Looks (three audience screens) windows: nothing cut (`cal.png`, `looks.png`).

## Repairs
- F1: New, Duplicate and Delete on the slides of the Props Editor make, copy and delete the prop, and the drawn slides are matched to their props by
  identity, not by position. Test: `propsEditorKeepsEachPropsSlide`.
- F2: Previous moves the same layer as Next. Test: `previousGoesBackInTheAnnouncement`.
- U1: the keys and the edit commands of the menu bar work in the Props Editor. Same test as F1.
- Seen in a picture: names of macros with a light colour were white on it. They are dark now.
