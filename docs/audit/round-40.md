# Audit round 40: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary
data, silent files only. Where clicks and keys are named they were synthesized; the rest was done by calling functions.

## F1 (functional, high). The Transitions window of a slide writes to the neighbour after a slide is deleted
**ProPresenter.** A transition set on one slide belongs to that slide (support article 360041342354, "Using Transitions in
ProPresenter"; read as a search summary). No source states what an open window does after a delete.
**OpenPresenter.** The window keeps cue positions, not slides (`src/qml/TransitionWindow.qml:17-18`, written at lines 38 and 49;
filled by `src/qml/ScreensOutputs.qml:25`). It is not modal, and its title ("Transitions") does not say which slide it is for.
The same fault was repaired for the Slide Actions window in round 39 (F3), not here.
**Reproduce.** "Amazing Grace". Right-click slide 3 > Transition…. In the main window Ctrl+click slide 1, press Delete. In the
Transitions window click "Push".
**Observed.** Push is stored on the old slide **4**. Slide 3, on which the window was opened, gets nothing.
**Why it matters.** The wrong slide moves differently on air, and nothing on the window shows it.
**Fix.** As in `ActionsSlideWindow.qml`: keep the slides' ids, look the positions up, close the window when the slides are gone.
**Test.** The steps above put Push on the slide the window was opened on.
**Confidence: high** (run; Ctrl+click, Delete and the click on "Push" synthesized, the context-menu entry triggered). That New
Slide and Undo shift it the same way is read, not run.

## F2 (functional, high). The Media Inspector of a slide turns into the next slide's inspector after a delete
**ProPresenter.** The Media Inspector adjusts one specific media item (support article 7200487649299, "What is the Media
Inspector?"; read as a search summary). No source states what it does after a slide is deleted.
**OpenPresenter.** The window keeps `path` and a cue position (`src/qml/MediaInspector.qml:15-16`, read and written at lines
21 and 33; opened by `src/qml/MediaBin.qml:429`).
**Reproduce.** "It Is Well": drop a red picture on slide 2 and a blue one on slide 3. Right-click slide 2 > Media Inspector…
(title "Media Inspector — red"). In the main window Ctrl+click slide 1, press Delete. In the inspector tick "Flip H".
**Observed.** After the delete the title reads **Media Inspector — blue**. "Flip H" is stored on the blue picture; the red one
stays unflipped.
**Why it matters.** Scaling, in and out points, effects and volume set from then on change another slide's media.
**Fix.** The same as F1: keep the slide's id. Better one shared helper for all windows that hold a slide, since this is the third.
**Test.** After the delete the title stays "red" and "Flip H" goes to the red picture.
**Confidence: high** (run; drops, Ctrl+click, Delete and the tick synthesized, menu entry triggered, the inspector's tab chosen
by setting its property).

## F3 (functional, medium). After a rename, the open Slide Actions and Transitions windows throw away what is entered
**ProPresenter.** No source. An open editor should edit its presentation or close; it should not ignore input silently.
**OpenPresenter.** Both windows keep the file path they were opened with (`src/qml/ActionsSlideWindow.qml:9` and 55,
`src/qml/TransitionWindow.qml:15`) and do not listen to `DocStore::documentRenamed`. Quick Edit does (repaired earlier).
**Reproduce.** "Plain Song", slide 2: open "Actions & Go to Next Timer…" and "Transition…". Rename the presentation to "Fresh
Name". In Slide Actions type 7 in "Go to Next after" and press Return; in Transitions click "Push".
**Observed.** Both windows stay open and the field shows 7. In "Fresh Name" the slide has Go to Next **0** and **no**
transition. The same steps without the rename store 7 and Push.
**Why it matters.** The operator sees the value accepted and finds during the service that the slide does not advance.
**Fix.** Follow `documentRenamed` as `QuickEditWindow.qml` does.
**Test.** The steps above store 7 and Push in the renamed file.
**Confidence: high** (run, with a control run without the rename; typing and clicks synthesized, the rename done by calling
`renamePresentation`). That the Media Inspector of a slide has the same fault is read, not run.

## UI / behaviour differences
None found that is solid enough to report.

## Covered without a finding to report
Run:
- Import, with the dialog's `selectedFile` set and `accepted` emitted (the dialog itself was not driven): a two-slide `.pptx`, a
  CP-1252 `.txt` with CRLF and "café" (read correctly), the same `.txt` again (becomes "New Hymn 2").
- Export Bundle accepted the same way, for a presentation with a dropped picture and a slide action, then imported again after
  the original picture file was removed: slides, picture and action are there.
- Slide actions: a slide with three actions copied and pasted with Ctrl+C / Ctrl+V, reordered with the window's arrow (clicked):
  only the copy changes; Ctrl+Z takes back one step.
- Messages: the same timer on two messages with different durations (showing the second restarts the shared timer, so the first
  shows the second's time); text of a live message changed by a call while the song advances; clearing leaves the timer
  running. Deleting a message above the one on air (right-click > Delete) leaves it on air.
- Editor during a show: PgDown and Right do not move the live slide; typed canvas text reaches the output when typing ends
  (known), undo brings the old text back, duplicate and new slide keep the live row. No source for what a clicker should do in
  the ProPresenter editor, so the silent PgDown is not listed as a finding.
- Keyboard: quick search by Ctrl+F, typing and Return; Space, number + Return afterwards; a slide hot key set in its dialog,
  then used; number + Return and the hot key after the Print dialog was closed.

Not run: Stage Editor, Looks, Props, Macros, Screens, Calendar, Timers and theme editor with slides changed meanwhile; build
order in the editor during a show; group hot keys (the one press tried proved nothing); library filter with the cursor in it;
Export Bundle with the "files from other folders" question.

## Repairs
- F1, F2, F3: one helper, `src/qml/SlideRefs.qml`, keeps the ids of the slides a window was opened for, looks their positions up
  after every change and follows a rename; the window closes when its slides are gone. Used by Transitions, Slide Actions, the
  Media Inspector and Quick Edit. The title of Transitions says which slide it is for. Test: `openWindowsKeepTheirSlide`
  (Transitions by clicks; the inspector's change by a call) and `slideActionsWindowKeepsItsSlide`. Not tested: Slide Actions
  after a rename, and Quick Edit after a deletion.
