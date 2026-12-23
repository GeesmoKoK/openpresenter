# Audit round 51: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform,
temporary data, Linux, Qt 6.10.3. Line numbers are those of the untouched files. No serious fault was found this
round: one functional finding and two UI findings.

## F1 (functional, medium-low). Passages saved one after another into a playlist are listed in reverse order
**ProPresenter.** "Save to Playlist" places the passage after the highlighted presentation, or at the end when nothing
is selected (Renewed Vision support, "Using Bibles in ProPresenter",
https://support.renewedvision.com/hc/en-us/articles/360041347594; seen as a search summary, not opened). Whether the
highlight then moves to the new item has no source.
**Reproduce.** Playlist [Song A, Song B], Song A selected. In the Bible view show Psalm 23:1 (test sample), Save to
Selected Playlist; show Psalm 23:2, save again.
**Observed** (the calls behind the menu item: `Bibles.show`, `Bibles.saveToPlaylist`). After the first:
A, 23:1, B. After the second: A, **23:2, 23:1**, B. The selection stays on Song A (index 0) each time. Going through the
playlist plays the second reading first. With nothing selected the order is right (read, not run).
**Cause.** `src/app/bible.cpp:735` inserts at `selectedItem() + 1`, and neither it nor `AppController::addToPlaylist`
(`src/app/appcontroller.cpp:470-480`) moves the selection to what was added.
**Fix.** After saving, select the new item (or remember it and insert after it).
**Test.** Two saves in a row give A, first, second, B.
**Confidence: high** (behaviour), medium that ProPresenter differs.

## U1 (behaviour, low). A one-slide group cannot be dragged to the end of the group before it, and the drop does nothing
**ProPresenter.** No source for this exact case.
**Reproduce.** Groups V1: a b c, C: d, V2: e f. Show mode, Grid. Drag d onto the right half of c.
**Observed** (the slide's payload dropped with real drag events). The order stays `V1:abc C:d V2:ef`, no undo step.
The same drag onto the left half of c gives `V1:abdc V2:ef`. So d can be put anywhere inside V1 except last. The drop is
accepted and the insertion mark is drawn like any other (read, not seen).
**Cause.** `src/app/slideops.cpp:243-250`: a drop at a group boundary of rows that are whole groups is taken as moving
the group; the end of the group before is where that group already is, so it returns nothing.
**Fix.** When the order of the groups would not change, fall through to joining the target group.
**Test.** That drag gives `V1:abcd`.
**Confidence: high.**

## U2 (behaviour, low). Return does nothing on a media item reached with the arrow keys
**ProPresenter.** No source.
**Reproduce.** Playlist with a presentation and an image. Keys only: Down until the image is selected, Return.
**Observed.** The media layer stays empty (`mediaSource` ""). Space (and Right) then show the image.
**Cause.** Return triggers only the selected slide (`src/qml/Main.qml` `case "Return"` → `grid.triggerSelected`,
`src/qml/SlideGrid.qml:124`); a media item has no slide. Space goes through `App.next`, which knows the item is waiting.
**Fix.** With a media item waiting to be triggered, let Return trigger it.
**Test.** The same keys: `mediaSource` is the image after Return.
**Confidence: high** (behaviour), low that it matters to ProPresenter users.

## Covered without a finding to report
- Dragging slides: live slide and live second occurrence in an arrangement are followed; a whole one-slide group moved
  in an arrangement; announcement slide followed and undone; Table view without groups. A drop below the visible part of
  the table does nothing, as expected. A one-slide group dropped inside another group disappears from the arrangements
  too: the intended "joins the group".
- Printing to PDF (6 per page): titles, labels and slide text placed well.
- Editor: rotation by its handle (90 degrees, one undo step), Distribute Horizontally (even gaps), ink position before
  and during editing for scale up, scale up/down, and large spaced struck-through text (at most 1 px apart; one-letter
  sample).
- Keyboard-only run through a playlist with headers, announcements, an image and two songs, ending with F1.
- A media playlist item whose file was removed: the screen keeps the previous picture, the item is marked missing and
  Notifications shows a dot.
- Text typed in CCLI Editor and Calendar is kept when the window is closed with the cursor still in the field.

## Side note (not counted)
- Stage editor: Undo is one history for all layouts. With layout B selected, Ctrl+Z removed an object just added to
  layout A (only A's small picture in the list shows it). An on-air layout can be changed this way.

## Not run
Mouse-only service; countdown and message in the service; double clicks, wrong playlist, deleting or renaming what is on
air; drag in Slides by Group, Continuous Playlist edge scrolling, timeline; stage chords/timers/messages and imports at
72 dpi; snap lines, wheel during an editor drag, coloured strike-through, columns.

## Repairs
- F1: a passage is placed after those already saved behind the selected item; the selection stays, so that nothing changes for who is
  showing. Test: `passagesInOrderAndReturnOnMedia`.
- U1: not changed. The end of the group before is the place where the dragged group already is; joining the two there would make one
  group of them when a group is put back where it was. Group ▸ in the slide menu, or a drop further inside, joins it.
- U2: Return shows the selected media item. Test: the same.
- Side note, the stage editor's undo: not changed.
- After the copy this audit used: the row count of a damaged file with a repeated group, and the item that owns the drag (round 50).
