# Audit round 34: OpenPresenter vs ProPresenter

Runs: build of the last commit, throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary data.
Canvas drags, Reflow clicks, keys, playlist drags and clear-group button/hot key were synthesized; set-up (inserting objects,
geometry, Looks, playlists) was done by calling functions; the network API was driven over localhost with a password.
ProPresenter's behaviour: web search only; nothing found on any of the points below, and each says so.

## F1 (functional, high). Reflow: the first click in another slide's text gives no cursor, and what is typed is lost
**ProPresenter.** No source looked up. A text editor that needs two clicks is a fault in any case.
**OpenPresenter.** When a block's text gets the focus it makes the block current (`src/qml/ReflowView.qml:203`). The click that
changes the current block ends with the focus on the block itself, not on its text (that the list view takes it for its new
current item is read from the behaviour, not proven). Only a click in the block that is already current works at once.
**Reproduce.** Open "Amazing Grace" in Reflow. Click the text of slide 3 once and type `qz`. Click it again.
**Observed.** After one click the text has no focus and `qz` appears nowhere. After the second click it has the focus. Same for
slides 2 and 4; slide 1 (current on entry) works at the first click. Space and Right after the single click do nothing either.
**Why it matters.** A typo fixed in the middle of a song: the operator clicks, types, and nothing happens, on every slide change.
**Fix.** After `currentIndex` changes, keep the focus on the text (e.g. `Qt.callLater(edit.forceActiveFocus)`, or make the
block a focus scope).
**Test.** One click in slide 3 of Reflow, type: the letters are in slide 3. The existing `reflowBlocks` only clicks block 0.
**Confidence: high** (run, real clicks and keys).

## F2 (functional, medium). Shift-drag of a selected object does not move it, it deselects it
**ProPresenter.** No source found on Shift or Option while dragging or resizing.
**OpenPresenter.** A drag with Shift is meant to stay on one axis (`src/qml/EditorCanvas.qml:259`), but Shift at the press also
toggles the selection (`:243-248`); a selected object is removed and nothing is dragged (`:253`).
**Reproduce.** Click a shape at 800,400, then hold Shift and drag it right.
**Observed.** It stays at 800,400 and the selection is empty.
**Why it matters.** The usual "select, then Shift-drag to keep it level" never works; the constraint is only reachable on an
object that was not selected, and then moves everything selected before as well (the last part read, not run).
**Fix.** Toggle on release, and only if the mouse did not move.
**Test.** The steps above: y unchanged, x moved, still selected. A Shift-click without movement still deselects.
**Confidence: high** (run).

## F3 (functional, medium). A playlist item cannot be dragged to another playlist
**ProPresenter.** No source found on dragging between playlists (the support articles found describe dragging from the library).
**OpenPresenter.** The playlist rows of the outline accept `doc`, `playlist` and media drops but not `item`
(`src/qml/LibraryPanel.qml:236`).
**Reproduce.** Playlist "SunA" open; drag one of its songs onto the playlist "SunB" in the list above.
**Observed.** Nothing: SunA unchanged, SunB empty, no message. The same drag onto a row of SunA moves the item.
**Why it matters.** Carrying a song from one service to the next needs a search for it again, and its arrangement set again.
**Fix.** Accept `item` there and add a copy of the item (arrangement included) to that playlist.
**Test.** The steps above: SunB has the song with the same arrangement.
**Confidence: high** (run).

## U1 (behaviour, high). Style buttons and the font list take the keyboard away from the text being edited
**ProPresenter.** No source found.
**OpenPresenter.** The B/I/U/S buttons (`src/qml/EditorInspector.qml:222-231`) take the focus on a click, and a font chosen
from the list (`:326`) does not call `typed()` as Return in the same box does (`:327`). Round 33 repaired only typed values.
**Reproduce.** Edit a text box, select the last word, click **B** (or choose a family from the list). Type `x`, press Escape.
Then, after **B**, press Space.
**Observed.** The formatting is applied, but the focus stays on the button (or the list). `x` does not reach the text and
Escape does not end the editing. Space presses B again: the word goes back to not bold.
**Why it matters.** Bold one word and carry on typing is the normal way of working; the next space undoes the bold.
**Fix.** `focusPolicy: Qt.NoFocus` on the inspector's buttons, and `typed()` after a choice from the list.
**Test.** The steps above for both controls: `x` replaces the word, Escape ends editing.
**Confidence: high** (run for B and the font list; the other inspector buttons by the code only).

## U2 (behaviour, medium). A placeholder cannot be filled: a song dropped on it lands above and the placeholder stays
**ProPresenter.** No source found that says whether a drop on a placeholder replaces it (only that placeholders are made with
"+" and filled later, from unofficial copies of the manual).
**OpenPresenter.** A drop on any row inserts before it (`src/qml/LibraryPanel.qml:390-395`, `src/app/appcontroller.cpp:468`);
the placeholder's menu has nothing to link a song. SPEC calls it an "empty slot to fill later".
**Reproduce.** Playlist with a header, a placeholder "Opening song" and songs. Drag a song onto the placeholder.
**Observed.** `Welcome | It Is Well | Opening song | ...`: both are there. Run with a playlist item; a new song from a search
or the library takes the same insert path (read).
**Why it matters.** A service made from a template keeps its "Opening song" rows until each is removed by hand.
**Fix.** A presentation or media dropped on a placeholder takes its place.
**Test.** Drop on a placeholder: same number of rows, the song where the placeholder was.
**Confidence: high** for the behaviour (run), **low** for what ProPresenter does.

## Covered without a finding to report
Run:
- Editor mouse: corner resize (plain, Shift keeps proportions), edge resize, resize of an object turned 90 degrees (opposite
  edge stays), rotate handle, undo of those, two quick moves are two undo steps; a shape inserted while the slide is on air
  shows in the preview's audience picture, and undo takes it away.
- Looks: a Look without slide, advance under it, a Look without media; a mask on a second screen only (layer data).
- Clear Group "media only" by button, hot key and slide action: media cleared, slide stays. Startup macro with a Look.
- Reflow on air in an arranged song: split of the live slide, merge back, merge upward, undo; show keys afterwards.
- Playlists: header, placeholder, same song twice, reorder by drag, duplicate.
- Timers over the API: start, +60, stop, resume, reset; page served; 401 without password.

Not run: align, distribute, layer order, lock, bullets, line spacing; Alt on resize changes nothing (run; no source that it
should); Quick Edit; change of group in Reflow; folders beyond creating them, rename, header actions, playlist template,
other arrangements of the same song, delete of a listed song; the remote page in a browser (read; it offers only the
presentation selected on the computer, no playlist).

## Side notes (not counted)
- A mask put on the live Look is gone when the same Look is chosen again (expected: the Look holds its mask).

## Repairs
- F1: a block of Reflow hands the focus the list gives it on to its text; one click is enough. Test: `reflowBlocks`.
- F2: Shift or Ctrl on a selected object takes it out of the selection only on release without a move; a drag moves the
  selection. While Shift keeps the drag level, snapping no longer moves it on the other axis. Test: `shiftDragKeepsTheSelection`.
- F3: an item dropped on the name of another playlist is copied there with its arrangement; the first playlist keeps it. Copy
  instead of move is our choice, without a source. Test: `playlistItemsAreDropped`.
- U1: the style, segment and check buttons of the inspector no longer take the keyboard with a click (Tab still reaches them), and
  a choice from a list gives it back to the text. Test: `editTextOnTheCanvas` (bold); the lists are not tested.
- U2: a song or media dropped on a placeholder takes its place; a header or another placeholder goes before it, as before. Our
  choice, without a source. Test: `playlistItemsAreDropped` (songs; media not tested).
