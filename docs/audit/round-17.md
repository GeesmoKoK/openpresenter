# Audit round 17: OpenPresenter vs ProPresenter

Runs: copy of the program, offscreen, fresh demo workspace, JavaScript through `--eval`, screenshots of the result.
The functions behind menus and buttons were called; no clicks or keys were sent.
Areas: saving, PowerPoint import, Looks, stage editor, Clear Groups, Edit mode at 1280x720.

## F1 (functional, high). When a presentation cannot be saved, nothing says so and the change is lost
**ProPresenter.** No source. Losing an edit silently is a fault by itself.
**OpenPresenter.** `DocStore::save` (`src/app/docstore.cpp:51`) returns false when the file cannot be written, and the
callers ignore it (`src/app/slideops.cpp:14`, `src/app/editorops.cpp:534` and `:1754`, `src/app/importers.cpp:1496`).
No notification is posted.
**Reproduce.** Make the library folder read-only. Amazing Grace, `SlideOps.setText(path, 1, "EDITED WORDS TONIGHT")`,
trigger slide 2: grid, preview and stage thumbnails show the new words, the bell has no dot. The file's checksum is
unchanged. Start the program again: slide 2 reads "I once was lost but now am found" again.
Same with a slide label on Holy Holy Holy (`SlideOps.setLabel`, the function behind the slide menu): shown, file unchanged.
**Why it matters.** A full disk, a permission problem or a locked file costs all of the day's edits, and the operator
learns it at the next start. Only the permission case was run.
Playlists and settings files are saved the same way and were only read (`src/app/ctlconfig.h:28`).
**Fix.** In `DocStore::save` (and `ctl::saveFile`) post a notification on failure, keep the document dirty, and tell
the operator again before quitting.
**Test.** Read-only folder, edit: `Notifications` has one entry naming the file.
**Confidence: high** (run).

## F2 (functional, medium). PowerPoint import drops table text without saying so
**ProPresenter.** Its import as pictures renders the slide as PowerPoint draws it, so a table stays visible
(https://support.renewedvision.com/hc/en-us/articles/360052171234, search extract only; the page itself did not load).
How its editable-text import treats tables: no source.
**OpenPresenter.** `readSheet` (`src/app/importers.cpp:639` and `:701`) collects only `sp` and `pic`. The text of a
table (`graphicFrame`) is read into a buffer that the next shape clears.
**Reproduce.** A three-slide .pptx; slide 3 has the title "Service times" and a table with "SUNDAY 10:00" and
"YOUTH FRIDAY 19:00". Import: slide 3 shows only "Service times". No message.
**Why it matters.** Times, rotas and offering figures are often tables; the slide goes on screen with only its title.
`docs/GAPS.md:51` already lists tables as not imported; the finding is that the operator is not told.
**Fix.** At least a notification "slide 3: table not imported"; better, each cell or row as text.
**Test.** Import such a deck: the cell text is on the slide, or a notification names the slide.
**Confidence: high** (run).

## U1 (behaviour, low). Long screen names run into each other in the Looks window
**ProPresenter.** No source; overlapping text is a fault by itself.
**OpenPresenter.** The column header is a `Text` with `Layout.preferredWidth: 170` and no elide
(`src/qml/LooksWindow.qml:92`).
**Reproduce.** Add audience screens "Lobby overflow monitor beside the coffee bar" and "Livestream lower thirds", open
Edit Looks. The first header is written across the second; both are unreadable where they meet.
**Why it matters.** The operator ticks layers per screen and must know which column is which.
**Fix.** `Layout.maximumWidth: 170; elide: Text.ElideRight` on that `Text`.
**Test.** Each header's painted width is at most its column's width.
**Confidence: high** (run, seen in the screenshot).

## Covered without a finding to report
- Edit mode and main window at 1280x720, stage editor, Screens window, Clear Groups window: nothing cut that matters (seen).
- Chord transposing and notations: read only (`src/core/chords.cpp`), not run.

## Side notes (not counted)
- A slide hidden in PowerPoint is imported as an ordinary, enabled slide (run). ProPresenter's text import reportedly
  keeps hidden slides too, and its image import skips them (same article, search extract), so it is not counted.
  Importing it as a disabled slide would be safer.

## Repairs
- F1: a presentation, theme, playlist or settings file that cannot be written gives one notification with its name; presentations and themes are tried
  again every ten seconds and when the program closes. Test: `failedSavesAreTold`. There is no question at closing time yet.
- F2: the text of a table comes in as a text box, a line for each row. Charts still do not, without a message. Test: `pptxTableIsText`.
- U1: the names of the screens in the Looks window are cut with an ellipsis at the width of their column (seen in a picture, no test).
