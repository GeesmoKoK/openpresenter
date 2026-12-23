# Audit round 52: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform,
temporary data, silent files only, Linux, Qt 6.10.3. Where clicks, keys or drag events are named they were synthesized; the
rest was done by calling functions. Line numbers are those of the untouched files. One functional fault was found, no new
UI difference.

## F1 (functional, high). At the last slide of the song on air, Right puts on air the first item of whatever playlist is being looked at
**ProPresenter.** No source found for which playlist Next follows when another one is open in the sidebar. Its interface
and remote API tell the playlist in view from the one on air (7.16 change log and third-party API tool listings speak of the
"focused" and "active" presentation or playlist), but none of that states this behaviour.
**Reproduce.** Playlist "Sunday": Amazing Grace, Holy Holy Holy. Playlist "Next Week": It Is Well. Open Sunday, click the
first slide, press Right up to the last one (7 of 7). Click "Next Week" in the sidebar to look at it. Press Right.
**Observed** (outline and slide clicked, keys synthesized). **It Is Well**, slide 1, goes on screen: a song from another
service. Just before the key, the "next item" name the stage display reads (`App.itemName(1)`) was still "holy-holy-holy".
Control without looking away: Holy Holy Holy, slide 1. With Amazing Grace also listed in the other playlist, Next goes on
with what follows it there (It Is Well) instead.
**Why it matters.** Looking at another playlist during the last song is ordinary; the next click of the clicker then shows
the audience something nobody prepared for this service.
**Cause.** `src/app/appcontroller.cpp:811-821`: past the end of the live song, `next()` walks `playlistItems()`, the items of
the playlist in view. `setCurrentPlaylist` (`:368`) clears the selection, and `followItems` (`:705-716`) sets `m_liveItem` to
-1 (or to a first occurrence of the same song in the other list), so the walk starts at item 0. `startedItem()` (`:674`)
already finds the started item in its own playlist and serves the stage; Next does not use it.
**Fix.** With nothing selected in the view, continue from `startedItem()` in its own playlist (and show it there), or stay on
the last slide.
**Test.** The steps above end on Holy Holy Holy (or stay on Amazing Grace), never on It Is Well.
**Confidence: high** (run), medium-low for what ProPresenter does.

## Judged: the stage editor's one undo history (noted as a side note in round 51, not counted)
Run: layout "Band" shown on the stage screen, a clock added to it, layout "Practice" selected, Ctrl+Z (key synthesized):
the clock leaves "Band", on the live stage screen; "Practice" stays as it was. After closing and reopening the editor,
Undo is still enabled, with "Practice" selected, and would act on the layout last edited.
Judgement: medium-low. Only the stage screen is affected, Redo restores it, and it needs the editor open. But nothing in
view changes except the small picture in the list. The theme editor jumps to the slide it undoes
(`src/app/editorops.cpp:687`, read), the props editor keys its history by document (read, not run), the mask editor is the
slide editor on one mask (read). The stage editor keeps one stack of the whole document (`src/app/stage.cpp:221-247`) and
restores without selecting the changed layout. Cheapest repair: select in the editor the layout that the undo changed.

## Covered without a finding to report
Run:
- Countdown of 2 s with a message "clear after timers", Show clicked twice after each run: both times it counts again from
  the start and clears itself. Clear All half way removes the message; the timer goes on.
- Dragging a slide near the bottom edge (drag events sent to the window, 56 slides): the view scrolls in Grid, Slides by
  Group and Table. The drop itself after scrolling, and the Continuous Playlist, were not run.
- Media Bin: triggering a cue whose file is gone leaves the previous picture on screen; a looping video stays on air while
  slides of two songs are clicked over it.

Read only:
- Audio playlist: missing tracks are passed over by Next and by every completion target (`src/app/audiobin.cpp:362-396`).
- Editor: the wheel during an object drag scrolls the canvas; the position is computed in page coordinates on each move
  (`src/qml/EditorCanvas.qml`). With the mouse held still after the wheel the object lags until the next move.

## Side notes (not counted)
- Media cue: an Out point set before the In point is stored (run: in 0.6, out 0.4) and ignored without a word; the inspector
  then shows the end of the file as Out (`src/qml/MediaInspector.qml`, `outPoint`, read).

## Not run
Double clicks during the show; deleting, renaming or cutting what is on air (covered in rounds 47-49); a whole service with
the mouse only (headers, announcement loop, prop, look, macro, then again); Continuous Playlist drags; timeline after slides
were moved; stage chords, imports and messages compared at 72 dpi; coloured strike-through, columns; snap lines and wheel in
the editor; Media Bin inspector with several selected; in/out with loop, rate and end behaviour played through; audio
playlist under changing songs.

## Repairs
- F1: with nothing selected in the playlist in view, Next goes on after the started item in its own playlist, which is then shown;
  at the end of that playlist nothing happens. An item selected on purpose is still started. What a song started from the library
  does at its end is not changed. Test: `nextStaysInThePlaylistOnAir`.
- The stage editor's undo and redo bring the layout they change into view. Test: `stageEditorInspector`.
