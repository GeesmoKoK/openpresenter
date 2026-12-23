# Audit round 24: OpenPresenter vs ProPresenter

Runs: copy of the program, offscreen, fresh copies of the demo workspace, JavaScript through `--eval`, screenshots.
The functions behind menus and controls were called; no clicks or keys were sent.
Areas: announcement layer, per-slide transition, Quick Edit, align / lock / delete / duplicate of slide objects.

## F1 (functional, medium). Text typed in Quick Edit is lost without a word if the presentation is renamed meanwhile
**ProPresenter.** No source found. Losing typed lyrics silently is a fault in any case.
**OpenPresenter.** The Quick Edit window keeps the path the presentation had when it was opened
(`src/qml/QuickEditWindow.qml:10,21`) and does not follow `documentRenamed` (the editor, timeline, builds and stage do,
e.g. `src/app/editorops.cpp:367`). On close, `quickSave` is called with the old path (`src/qml/QuickEditWindow.qml:29-33`,
`src/app/editorops.cpp:1735`), finds no text to write and returns false, which nobody reads.
**Reproduce.** Open Quick Edit on slide 1 of "Plain Song". Type `TYPEDFIX` at the end. In the main window rename the
presentation to "Renamed Song" (`App.renamePresentation`). Close Quick Edit, trigger slide 1.
Observed: the window title still says "Quick Edit — Plain Song"; the live text is
"One two three four\nFive six seven eight". Without the rename the same steps give "...eightTYPEDFIX".
**Why it matters.** The window stays open beside the show, so a rename in between is possible, and the correction is gone.
**Fix.** Follow `documentRenamed` in the window.
**Test.** Rename while Quick Edit is open, close: the renamed file holds the typed text.
**Confidence: high** (run; the text was inserted by script, not typed).

## U1 (behaviour, medium). The announcement slide that is on air is not marked in the slide view
**ProPresenter.** The live slide of an announcement presentation is marked in green (recorded in `docs/SPEC.md:221` as
[KB]; a web search summary of Renewed Vision's "The Announcement Layer" article says the same, but reading the article
itself only confirmed the green destination icon).
**OpenPresenter.** No slide is marked at all. A tile is live only if `App.livePath` / `App.liveRow` match
(`src/qml/SlideSection.qml:19,244`), and an announcement trigger returns before those are set
(`src/app/appcontroller.cpp:722-725`).
**Reproduce.** Set "Plain Song" to destination Announcements, click slide 3. Observed: the preview shows "Sing it out /
Sing it loud" and `Screens.announcementSlide` drives the layer, but all four tiles look alike; the transport bar is on
"Presentation".
**Why it matters.** With a looping announcement, or when stepping with the arrows, the operator cannot see which slide is
up or which comes next.
**Fix.** Mark the tile (and table row, `SlideSection.qml:286`) that matches `Screens.announcementPath` /
`announcementSlide` with the announcement green.
**Test.** After the trigger exactly that tile has the green outline, and it moves with Next Announcement.
**Confidence: high** for grid view (run). Table view: read only.

## U2 (behaviour, low). A slide with its own transition looks like every other slide
**ProPresenter.** A transition icon appears on the thumbnail when the slide has a local transition (web search summary
of Renewed Vision's guides; the page text could not be opened to confirm it).
**OpenPresenter.** The tile gets only the cue's actions, label, hot key and timer (`src/qml/SlideSection.qml:229`);
nothing carries the slide transition to `SlideTile.qml`.
**Reproduce.** Give slide 2 of "Plain Song" the slide transition Cut (global: Dissolve 0.5 s). Observed: the value is
stored (`Transitions.slideTransition` returns "cut"), slide 2's tile is identical in form to the others.
**Why it matters.** A slide that cuts, or dissolves for seconds, surprises the operator, and there is no way to find which
one has the override without opening each slide's Transition window.
**Fix.** A small transition icon on the tile when the slide has its own transition.
**Test.** The icon shows on that slide only and goes away with "Default".
**Confidence: high** for the missing marker (run, grid view); medium for ProPresenter.

## Covered without a finding to report
- Align left / right on several objects with one locked: the locked one stays, the other moves.
- Remove Selected and Cut on a locked object leave it in place.
- Quick Edit without a rename saves on close and the live text follows.

## Side notes (not counted)
- A locked object can still be moved and resized with the position and size fields of the inspector (x 100 to 500,
  width 200 to 50, by `setProp`). No ProPresenter source checked.
- Not covered: builds during a show on stage and audience, Next/Previous Background, grouping and resizing several
  objects on the canvas, partial text formatting, tables, themes, two-translation Bible slides, print layouts, search,
  mouse drags, tool windows at 1280x720.

## Repairs
- F1: the Quick Edit window follows the presentation to its new name. Test: `quickEditFollowsARenamedSong`.
- U1: the announcement on air is outlined in green, in the grid and in the table, beside the live slide's own colour.
  Test: `slidesShowAnnouncementsAndTheirTransition` (grid; the table is not tested).
- U2: a slide with its own transition has the transition icon on its label bar. Test: the same one.
