# Audit round 39: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary
data, silent files only. Where clicks and keys are named they were synthesized; the rest was done by calling functions.

## F1 (functional, high). In Bible mode the keyboard stays with the show: typing a reference advances the live slide
**ProPresenter.** Ctrl+Alt+B opens Bibles (Renewed Vision support, "Keyboard Shortcuts in ProPresenter", 360042123293); a
passage is typed in the search field and Enter runs it ("Using Bibles in ProPresenter", 360041347594; both read as search
summaries). No source says that the cursor is put in that field. Typing a reference must not move the live slide in any case.
**OpenPresenter.** Entering Bible mode gives the passage field no focus, and Space stays a "next slide" key there
(`src/qml/Main.qml:171-174`; `src/qml/BibleView.qml` takes no focus when shown).
**Reproduce.** A song live on slide 2. Press Ctrl+Alt+B (or click Bible in the toolbar) and type `Psalm 23:1`, Return.
**Observed.** The field has no focus and stays empty. The space after "Psalm" sends the next slide of the song to the audience
(slide 2 to slide 3); Return looks nothing up. By the toolbar button, typing `1 Jn 1 1` moved the song from slide 1 to slide 4.
From the keyboard alone, 19 Tabs are needed to reach the field.
**Why it matters.** The operator prepares the reading while the song is on air, and the song jumps under the congregation.
**Fix.** Put the cursor in the passage field on entering Bible mode. The clicker's PgUp / PgDn should then still step while the
field has the cursor (today any text field stops them).
**Test.** Ctrl+Alt+B, type a reference with spaces: the field holds it, the live slide is the same.
**Confidence: high** (run; keys and the toolbar click synthesized).

## F2 (functional, high). While a timeline records, everything triggered is run twice
**ProPresenter.** With Record armed, what is triggered is placed on the timeline at the playhead (support article 55087512188947,
"Using Timelines in ProPresenter", read as a search summary). Placing it there does not run it again.
**OpenPresenter.** The new cue gets the time of the playhead (`src/app/timeline.cpp:49-53`), and the next tick fires every cue
from that time on, that one included (`src/app/timeline.cpp:250-275`, `due` takes `>= from`).
**Reproduce.** Slide 2 of a song carries the action Timer > Increment 60 s (timer at 00:05:00). Open the timeline, click Record,
click Play, click slide 1, press Right.
**Observed.** Each trigger is emitted twice (4 for one click and one Right), and the timer reads **00:07:00**. Same steps without
Record: 2 triggers, 00:06:00. Only one cue per trigger is written.
**Why it matters.** Actions of recorded slides act twice during the take: timers jump, media and audio actions start again.
**Fix.** Do not fire the cue that has just been recorded in the same run (skip it until the playhead has passed or looped).
**Test.** The steps above give 00:06:00 with Record on.
**Confidence: high** (run; clicks and keys synthesized, the slide action set by a call). That recorded media, message and clear
actions are also repeated follows from the same lines: read, not run.

## F3 (functional, medium). The Slide Actions window stays on a position, not on its slide: after a delete it edits another slide
**ProPresenter.** No source. An editor opened on one slide should not change another one.
**OpenPresenter.** The window keeps the cue index (`src/qml/ActionsSlideWindow.qml:11-20`, used by `save` and by the list).
**Reproduce.** Slide 3 has Clear Audio, slide 4 has Clear Messages. Right-click slide 3 > Edit Action > Clear: Audio. With the
window still open, in the main window Ctrl+click slide 1 and press Delete. In the window, click "-" (Remove Action).
**Observed.** The window is still titled `Slide Actions — 3` and now lists **Clear: Messages**, the action of the old slide 4.
"-" removes that one; the slide the window was opened on keeps its Clear Audio.
**Why it matters.** The window is not modal. After a slide is added or deleted, what is changed lands on a neighbour.
**Fix.** Remember the slides by their ids and look the index up when reading and saving; close the window if the slide is gone.
**Test.** The steps above remove Clear Audio from the slide that had it, and slide "old 4" keeps its action.
**Confidence: high** (run; Ctrl+click, Delete and "-" synthesized, the context-menu entry triggered, not clicked). That New
Slide or Undo shift it the same way is read, not run.

## U1 (behaviour, low-medium). A renamed arrangement keeps its old name on the playlist item
**ProPresenter.** An arrangement chosen for a playlist item is saved with the playlist, and arrangements are renamed in the
Arrangement Manager (support article 360041809973; read as a search summary). No source states that the playlist row follows a
rename; showing a name that no longer exists is a fault in any case.
**OpenPresenter.** The playlist row shows the name stored in the item (`src/app/appcontroller.cpp:396-397`,
`src/qml/LibraryPanel.qml:365`); `renameArrangement` changes the presentation only (`src/app/importers.cpp`,
`LibraryOps::renameArrangement`).
**Reproduce.** Song in a playlist. Arrangement button > New Arrangement… "Short" (the row reads `· Short`). Arrangement
Manager > Rename > "Evening".
**Observed.** Header and arrangement box read **Evening**, the playlist row still reads **Short** (checked in a picture too).
**Why it matters.** With the same song twice in a service, the row name is how the operator tells the two apart.
**Fix.** Show the name the presentation has for the item's arrangement id, keeping the stored one for a missing arrangement.
**Test.** After the rename the row reads Evening.
**Confidence: high** (run; menus, buttons clicked and names typed).

## Covered without a finding to report
Run:
- Print: Ctrl+P, Save PDF… clicked, the file dialog accepted by a call: two pages with the slides and their group names.
- Import File and PowerPoint, Export Text and Bundle: each dialog opened and closed with Escape; nothing imported or written.
- A macro with two actions that call itself: stops by itself after 1023 runs in 0.14 s, without a message.
- Arrangements: new, rename, duplicate; the same song twice in a playlist with two arrangements, stepped to the end with Right:
  each item follows its own order.
- Media Bin: a playing cue renamed from its menu; Alt+Right, Alt+Right, Alt+Left step both ways.
- Theme: applied from the toolbar popover with a click; a later change of the theme leaves the slide as it was; Ctrl+Z undoes
  the apply.
- Timeline record: slide clicks, Right and F1 are all written as cues.
- A service by keys (header, song, image cue, announcement, song with a Look action on slide 2, F1, F7, F2, F3): Down and Right
  go through the items, the Look changes, the stage's item and next names follow (read from the program's values, the output
  pictures were not looked at).

Not run: a message and a timer started by keyboard in the service; a file actually imported through the dialog; export
accepted through the dialog; a change of arrangement order by dragging while on air; copying one action to another slide and
reordering actions; Media Bin sort (no such command found by reading).

Side note: Duplicate in the Arrangement Manager logs `ArrangementStrip.qml:178: ReferenceError: root is not defined` (the row is
rebuilt before `root.rev++`); nothing visible follows from it.

## Repairs
- F1: opening the Bible puts the cursor in the passage field, unless a verse is live there. PgUp / PgDn step the show from that
  field too. Test: `bibleTakesWhatIsTyped` (by Ctrl+Alt+B; the toolbar button was not clicked).
- F2: the playhead is past what has just been recorded. Test: `timeline` (recorded slides; other actions use the same lines, not run).
- F3: the window keeps the ids of its slides, and closes when they are gone. Found while testing: closing it that way made the
  field with the cursor write its seconds to the neighbour; repaired. Test: `slideActionsWindowKeepsItsSlide` (Go to Next
  seconds; the "-" button uses the same slide number, not run).
- U1: renaming an arrangement renames it in all playlist items that use it. Test: `renamedArrangementIsRenamedInThePlaylist`.
