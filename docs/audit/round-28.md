# Audit round 28: OpenPresenter vs ProPresenter

Runs: copy of the built program, fresh copies of the demo workspace, offscreen platform. Mouse and keys were synthesized
inside the program (Qt's `TestCase`); objects were set up by calling the functions.
Areas: rename and names, a few drags, keys after clicking in panels.
ProPresenter: no source was looked up for any finding below. Each is a fault in its own right.

## F1 (functional, high). A name that begins with a dot makes a library or a song disappear
**ProPresenter.** No source. A rename that hides the songs is a fault in any case.
**OpenPresenter.** Names are not checked for a leading dot (`LibraryOps::renameLibrary`, `src/app/importers.cpp:1771`;
`safeName`, `src/app/appcontroller.cpp:158`; `AppController::createLibrary`, `:142`). The lists skip hidden files and folders
(`libraries()`, `:104`; `refreshLibrary()`, `:153`).
**Reproduce and observed.**
- Right-click the song `Amazing Grace` > Rename, type `.Grace`, Return (real clicks and keys): the file is `.Grace.pro`,
  still selected, and gone from the library list. Switching library and back does not bring it up.
- Right-click the library `Default` > Rename, type `.Default`, Return: the library list reads `Youth` only. The folder
  `Libraries/.Default` holds all the songs; the current library is still `.Default`.
- By function call: New Library `.New` returns true and is not listed; New Presentation `.Hello` is created and not listed.
**Why it matters.** A whole library looks deleted, and nothing in the program brings it back.
**Fix.** Strip or refuse a leading dot wherever a file or library name is made (and say so).
**Test.** Each of the four ways above with a dot name: it is refused, or the entry is still listed.
**Confidence: high** (run). Restart not run; the listing code is the same.

## U1 (behaviour, medium). Rename for a prop or a macro opens with the keyboard outside the name field
**OpenPresenter.** The rename dialogs have no `onOpened` that focuses the field (`src/qml/PropsPanel.qml:116-123`,
`src/qml/MacrosPanel.qml:160-167`; the library's dialog has one, `src/qml/LibraryPanel.qml:579`).
**Reproduce.** Props tab, right-click the prop `Logo` > Rename…, type `zq`, press Return. The same for a macro `Sermon`.
Observed: the focus is on the dialog, not the field; the name stays `Logo` / `Sermon`; the dialog stays open after Return.
Escape closes it. Control: the same on a media cue renames it.
**Fix.** `onOpened: { renameField.forceActiveFocus(); renameField.selectAll() }`.
**Test.** Open each rename dialog, type, Return: renamed and closed.
**Confidence: high** for Props and Macros (run). `src/qml/AudioBin.qml:196-203` has the same code (read, not run).

## U2 (behaviour, medium). The rename box of screens and stage layouts: an empty name is taken, Escape does nothing, a click away drops the text
**OpenPresenter.** The box handles only Return and loss of focus, and the latter just hides it
(`src/qml/ScreensWindow.qml:106-114`, `src/qml/StageEditor.qml:103-111`); `Screens::setScreen` (`src/app/screens.cpp:483`)
and `StageLayouts::renameLayout` (`src/app/stage.cpp:335`) take any name.
**Reproduce.** Open the Screens window (and, separately, the Stage Editor), start the rename box of the first entry.
Observed, the same in both:
- Backspace, Return: the entry has an empty name (`["", "Stage"]`; layouts `["", "Current/Next + Clock", ...]`).
- Type `X`, click elsewhere in the window: the box goes, the name is unchanged.
- Type `Y`, press Escape: the box stays open.
**Why it matters.** A nameless screen or layout in every menu; the two usual ways to leave the box do not behave as in the
other rename places.
**Fix.** Ignore an empty name, commit (or at least say nothing is kept on purpose) on loss of focus, close on Escape.
**Test.** The three steps above in both windows.
**Confidence: high** (run; the box was started by calling `start()`, the function a double-click calls; keys and the click
were real).

## U3 (behaviour, low). A library rename that is refused says nothing
**OpenPresenter.** `renameLibrary` returns false for an existing name or a `/`, and the caller ignores it
(`src/qml/LibraryPanel.qml:464`); deleting a library, by contrast, reports its failure (`:589`).
**Reproduce.** Create library `Youth`. Right-click it > Rename, type `Default`, Return; again with `Youth 9/10`.
Observed: the dialog closes, the libraries are still `Default`, `Youth`, no message.
**Fix.** Show the reason (`root.fail`).
**Confidence: high** (run with real clicks and keys).

## Covered without a finding to report
Run:
- Rename of a media cue through its dialog: works.
- Drags with the mouse: playlists sorted in the outline (above and below), a group moved in the arrangement strip (both
  directions; the console logs `ReferenceError: proxy is not defined` at `src/qml/ArrangementStrip.qml:70` after each drop,
  with no visible effect: the drag label is hidden and the order is right).
- Keys after choosing an entry in the drop-downs of the Show Controls area (stage layout, timers/props/macros collections):
  Space, Right, Down and Page Down still reach the show.
- Keypad `3` + Enter jumps to slide 3; Page Down / Page Up step forward and back.

Not covered:
- Point 1 (click through, tab, wheel, type and switch in Media Inspector, Props Editor, Stage Editor, Messages, Calendar,
  Screens inspector, Settings, theme editor, Clear Groups, multi-line fields): not run. The Messages editor and the editor's
  notes save before another entry is picked (read only).
- Media cue dragged to a slide, between slides, to another bin playlist; timeline chips: not run.
- Keys after clicking in Audio Bin and Live Video; hot key letters also used by a menu: not run. A sweep over the buttons of
  the Show Controls tabs was inconclusive (offscreen focus after opened windows) and is not counted.
- Rename of an arrangement, a media playlist, and names that already exist for playlists, screens and layouts: not run.

## Repairs
- F1 and U3: libraries and presentations get their file name from one rule everywhere (`pp22::cleanName`, already used for imports):
  no leading dot, no characters that some system refuses, no dot at the end. `.Grace` becomes `Grace`, `Youth 9/10` becomes
  `Youth 9-10`. A refused library rename says so. Test: `namesDoNotHideThings`. A library or song already hidden by the fault is
  not brought back: rename its folder or file without the dot.
- U1: the rename dialogs of props, macros and the Audio Bin start in the field, and Return accepts. U2: the rename boxes keep what
  was typed when you click elsewhere, Escape leaves the old name, an empty name is not taken (here and for looks, masks, macros,
  props, clear groups, arrangements and audio playlists). Test: `renameBoxes` (macros, props, screens, stage layouts).
- Also: nothing could be moved to the trash on an account without a data folder; and the console error after a group was dropped in
  the arrangement strip.
