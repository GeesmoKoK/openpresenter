# Audit round 48: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform,
temporary data. Line numbers are those of the untouched files. Two functional findings and one UI finding.

## F1 (functional, high). Ctrl+Z while editing text on the canvas or in Quick Edit erases the slide's own text
**ProPresenter.** No source for this case (undo in an editor removing text the user did not type). It is a fault by itself.
**Reproduce (a, canvas).** Song with slide 1 `alpha bravo charlie / delta echo`. Double-click the thumbnail, double-click
the text box, type nothing. Ctrl+Z three times, Escape, Ctrl+S.
**Observed.** After each Ctrl+Z: second line gone and an empty one left; then only `alpha bravo charlie`; then nothing.
Saved file: slide text is empty. Triggered, the live slide is blank.
**Reproduce (b, one Ctrl+Z too many).** Slide `zulu yankee / xray`. Edit, Ctrl+End, type `X`, Ctrl+Z twice, Escape, Ctrl+S.
**Observed.** The first Ctrl+Z removes X, the second removes `xray`. Saved: `zulu yankee`.
**Reproduce (c, Quick Edit, slide on air).** Trigger slide 1, right-click > Quick Edit…, Ctrl+Z three times, close.
**Observed.** The stored text and the live text are both empty: the wall goes blank.
Recovery: after leaving the canvas editor, one Ctrl+Z of the editor brought the text back (run). After Quick Edit it was
not tried.
**Cause.** `fillText` loads the stored text into the TextEdit's document with cursor edits and leaves them on that
document's undo stack (`src/app/editorops.cpp:1690-1712`; used by `beginText`, `:1729`, and `quickLoad`, `:1773`).
**Fix.** `d->clearUndoRedoStacks()` at the end of `fillText`. Tried in the copy: (a), (b) and (c) then keep the text, and
`canUndo` is false in an untouched box.
**Test.** Edit, Ctrl+Z several times without typing, leave: the text is as before. Same in Quick Edit.
**Confidence: high.**

## F2 (functional, medium). Select all + paste on the canvas loses the centring, and plain text also the size
**ProPresenter.** Its shortcut list has a separate "Paste and Match Style"
(https://support.renewedvision.com/hc/en-us/articles/360042123293; seen only in a search summary). No source says what a
plain paste does there.
**Reproduce (a).** Box with centred 60 pt text (`\qc \fs120`). Copy `new words / second line` in another program. In the
box: Ctrl+A, Ctrl+V, Escape.
**Observed.** Stored as left aligned, 72 pt (`\ql \fs144`), both lines. Typing over the same selection keeps centre and
60 pt (run).
**Reproduce (b).** Slide A centred with one word bold and underlined: Ctrl+A, Ctrl+C. Slide B (centred): Ctrl+A, Ctrl+V.
**Observed.** Bold, underline and the soft line break arrive; the first paragraph becomes left aligned, the others stay
centred. It shows in the thumbnail.
Pasting at a cursor without selecting all was not run, nor paste in Quick Edit.
**Cause.** `canvasTextEdit` uses the TextEdit's own paste with no handling of the block and character format of what it
replaces (`src/qml/EditorCanvas.qml:383`); that this is Qt's default behaviour is inferred.
**Fix.** Take over Paste: keep the block format of the selection's start, and give unformatted text its character format.
**Test.** (a) stays `\qc \fs120`; in (b) every paragraph stays centred.
**Confidence: high** that it happens; medium on ProPresenter.

## U1 (behaviour, medium). With many groups the Group menu cannot be wheeled to its end (round 47's jump is still there)
Round 47 saw the wheel jump back with 40 groups, repaired only the row order and said the jump was not tried again.
**ProPresenter.** No source.
**Reproduce.** Window 1280x720, 40 groups in Settings (45 rows in the menu), Amazing Grace. Right-click a slide > Group.
Wheel down over the submenu.
**Observed.**
- 40 groups, first opening: 40 notches, position stays 0. "Other…" is at y 1069 in a 720 px window.
- 50 groups: the position goes 70, 139, 210 and jumps back to 0, again and again; nothing below is reached.
- 60 groups: the same, jumping back after about 490 px. "Other…" is never reached.
- 40 groups, Down arrow 45 times: the highlight reaches "Other…" but the list does not move, so Return would act on a row
  that is not on screen. With 50 or 60 groups the list followed only partly or not at all.
- Dragging the list with the button held does scroll it.
- 30 and 35 groups scrolled. At 950 px height, 40 groups scrolled to near the end.
Control: the same menu built with a plain `Repeater` and no fixed rows under it scrolled with the wheel without jumping.
**Cause (inferred, the fix was run).** The submenu's ListView has rows of different heights (items and the separator) and
only estimates its content height while scrolling; the values seen change (1104, 1089; 1344, 1329), and the position is
reset. `src/qml/Menu.qml:7`, rows in `src/qml/SlideGrid.qml:253-263`.
**Fix.** In `Menu.qml`, make all rows exist: `Component.onCompleted: contentItem.cacheBuffer = 100000`. Tried in the copy:
40 and 50 groups then wheel to the end and stay there.
**Test.** 40 and 50 groups, 720 px: wheel until it stops; "Other…" is inside the window.
**Confidence: high** that it happens (offscreen, synthesized wheel, angle steps of 120).

## Covered without a finding to report
- Point 1 (run): themes popover with 60 themes scrolled steadily downwards (120 notches reached 5413 of about 7400, no
  jump; the very end was not reached). "Move to" with 40 folders wheeled to its end, "Fold 40" visible (menu opened by code
  at a fixed place, submenu by a click).
- Point 2 (run): New Library and New Playlist Folder from "+" and New Header (its menu item called by code) open a name box
  with the cursor in it; typing did not move the show; Return and Escape closed it and Right went on. Space after New
  Library advanced the show. Cancelling the Bible import dialog leaves the cursor in the passage field. Markers were not
  run.
- Point 3 (run): the live playlist deleted: the slide stayed and Right went through the song. The live arrangement deleted
  in the Manager: the slide stayed and Right continued in Master order. A file dropped on the live slide while it advanced
  by itself: the action was added, the show kept advancing. Deleting a group was not run; slides cannot be dragged (known).
- Point 4 (run, pictures of windowed outputs): a background dropped on a slide; a 4:3 second screen (letterboxed); a
  letterbox mask on it only; a prop under a message; an announcement on the second screen only. All as declared. A look with
  a lower-third theme was not repeated (run in round 47); alpha key was not run.
- Point 5 (run): Shift+arrows, Ctrl+A, Home/End, Shift+Return and Return, undo and redo of typing and styles; the words and
  breaks matched in the thumbnails, Reflow and the saved file.

## Repairs
- F1: loading the text leaves nothing to undo, on the canvas and in Quick Edit (`fillText`). Test: `undoAndPasteInTheText` (the
  canvas; it fails without the repair. Quick Edit loads with the same function and was not run).
- F2: Paste keeps the alignment of the paragraph it lands in; plain text also takes the font, size and style of what it replaces.
  Styled text keeps its own letters, as before. The same in Quick Edit and by Edit > Paste, which pasted objects while a text was
  being typed. Test: `undoAndPasteInTheText` (canvas, by Ctrl+V; plain and styled). Our choice, no source.
- U1: all the rows of a menu exist from the start. Test: `longMenusScrollToTheirEnd` (40 and 50 groups at 720 px; it fails without
  the repair). The arrow keys in a long menu were not tried again.
