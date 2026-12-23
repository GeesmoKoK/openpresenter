# Audit round 16: OpenPresenter vs ProPresenter

Runs: copy of the program, offscreen, fresh demo workspace, JavaScript through `--eval`.
The UI functions behind the menus and buttons were called; no clicks or keys were sent. Areas: slide size, messages with themes, Reflow, printing.

## F1 (functional, high). Changing the slide size leaves every object where it was: lyrics run off the slide, on screen too
**ProPresenter.** No source found for Pro 7 on what the size change does to objects. This is a fault by itself.
**OpenPresenter.** Presentation inspector ▸ Size only rewrites each slide's canvas size (`src/app/editorops.cpp:1270`); element bounds stay in the old coordinates.
**Reproduce.** Amazing Grace, set 1024 × 768 (`EditorOps.setProp("pres.size", ...)`), trigger slide 1. Every thumbnail and the live preview read
"Amazing grace how / That saved a wr", the rest cut off at the right, and the text sits low.
The other presets (1280 × 720 too) go through the same code (read, not run).
**Why it matters.** Picking a size from the offered list breaks every slide of the song.
**Fix.** In `size`, scale each element's bounds (and margins, font size if wanted) by new/old.
**Test.** After 1920×1080 → 1280×720 every element lies inside the slide.
**Confidence: high** for the behaviour (run).

## F2 (functional, medium). A message with a two-box theme puts the theme's placeholder word on air
**ProPresenter.** Messages can use a theme/template (https://support.renewedvision.com/hc/en-us/articles/360011515174, search extract).
No source on how it treats further text boxes.
**OpenPresenter.** `msgtext::buildSlide` (`src/app/messages.cpp:71`) puts the message into the first text box, stops, and keeps the others' words.
**Reproduce.** New theme (the built-in starter layouts). Message `Parent of child {Number} please come`, Number = 42, theme layout
**Title and Text**, Show. Preview: the message, and under it a line reading `Text`.
**Why it matters.** A placeholder word in front of the congregation; one of the three layouts every new theme starts with does it.
**Fix.** Empty the other unlinked text boxes of the theme slide (keep linked text and pictures).
**Test.** `buildSlide` with a two-box theme: the second box's plain text is empty.
**Confidence: high** (run).

## U1 (behaviour, medium). Slides that are not 16:9 are shown stretched in the grid, the preview and the printout
**ProPresenter.** No source; distorting the slide is a fault by itself.
**OpenPresenter.** The boxes are fixed at 16:9 and the slide is scaled to fill them: thumbnails (`src/qml/SlideTile.qml:51`,
`src/qml/SlideSection.qml:209`), painting (`src/app/slideview.cpp`, `render::paintSlide` into the whole item), PDF (`src/app/housekeeping.cpp:46`).
**Reproduce.** Amazing Grace at 1024 × 768, insert a shape (square). Thumbnails are 16:9 and letters are visibly widened.
`writePdf`, 2 per page: pages show 16:9 pictures and the square is about 110 × 82 px at 60 dpi (1.34 wide).
The audience output window was not checked. Wide walls (e.g. 3840 × 1080) would be squeezed the same way (read, not run).
**Why it matters.** The operator cannot trust the thumbnail for layout on a 4:3 or wide screen.
**Fix.** Fit by the slide's own ratio (letterbox) in `SlideView::paint` and in `writePdf`.
**Test.** Render a square on a 1024×768 slide into a 16:9 item: it stays square.
**Confidence: high** (run).

## Covered without a finding to report
- Reflow on a slide with two text boxes shows and edits only the first (run: the second box's text is in no block; `src/app/reflow.cpp:17`).
  Not counted: Renewed Vision's ProPresenter 6 Reflow documentation, from a search extract, says it is meant for one text box per slide.
  It does matter for imported PowerPoint title + body slides (read, not run).
- Read only, nothing provable found in the time: theme apply, Clear Groups, macro actions.

## Repairs
- F1: another slide size takes the objects along: places and sizes in proportion, text, margins, lines and shadows by the smaller of the two factors.
  Test: `slideSizeTakesTheObjectsAlong`.
- F2: in the theme of a message, further text boxes that still hold their placeholder are empty; words of the theme itself stay.
  Test: `messageThemeWithTwoBoxes`.
- U1: a slide of another shape than its frame keeps its proportions in thumbnails, preview, outputs and printouts. Same test as F1.
- From the list of known faults: Clear All also stops delayed actions that are still waiting; clearing the slide stops those of the slide. A clear that
  is itself an action leaves its neighbours alone. Test: `clearingStopsWhatIsStillWaiting`.
