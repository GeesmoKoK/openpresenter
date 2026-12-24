# Audit round 56: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions `r56*` in a copy of `tests/test_e2e.cpp`, offscreen platform,
temporary data, Linux; the fluid check also on headless mutter (`tests/wayland.sh`). The build has no build type (`-O0`);
`renderer.cpp` and `imagefx.cpp` were built with `-O2` for the timings. Drops were synthesized drag and drop events; several
other steps were done by calling functions. Line numbers are those of the untouched `src/` files. Three functional faults,
no separate UI difference.

## F1 (functional, high). The Fluid background stays a still picture after the program has shown no motion background for a while
**ProPresenter.** No source: it has no drawn backgrounds (its motion backgrounds are video loops, which play at once).
**Reproduce.** Media Bin with a Fluid background (the first and default type). Put it on air, Clear All, wait 60 s, put it on air
again. (Cues added and triggered by function calls.)
**Observed.** First time, after 8 s: `grown` 1, the fluid moves. After the 60 s gap, 8 s after the trigger: `grown` 0
(`begun` 119.0, clock `now` 68.0) and the output shows only the still picture (seen on the real Wayland renderer: a flat blue
gradient instead of the eddies). It would start about as many seconds later as the clock had run before the gap, plus 5:
after a 40-minute sermon, about 40 minutes of still picture.
**Cause.** `src/qml/GeneratedBackground.qml:23` notes `begun` when the fluid is loaded, while the shared clock still counts
from its last start; only then does `count()` (`:18`) call `Backgrounds::use(true)`, which restarts the clock when nothing else
was shown (`src/app/backgrounds.cpp:152`). `now - begun` is then negative and `grown` (`:13`) is 0; it sets the opacity of the
drawing over the still picture. `grown` also gates the Save / Add buttons of the background window.
**Fix.** Do not restart the clock under a background that already took its start time (for example call `use()` before
reading `seconds()`, or never restart it).
**Test.** The steps above: `grown` is 1 eight seconds after the second trigger.
**Confidence: high.**

## F2 (functional, high). Files dropped on the Library panel are ignored when the list is full, and on playlist rows always
**ProPresenter.** A .pptx can be dragged into a playlist, a library or a placeholder (Renewed Vision,
[Importing PowerPoint files natively](https://support.renewedvision.com/hc/en-us/articles/45377042213011-Importing-PowerPoint-files-Natively-within-ProPresenter),
search extract only).
**Reproduce** (two .pptx and a .txt dropped together, window 1600x960).
1. Library with 15 presentations (list 277 px high, content 360 px). Drop on the list at the top, middle, bottom, after
   scrolling to the end, and on the slide grid.
2. Open a playlist with 3 items. Drop on one of its rows.
**Observed.** Nothing at all in any of these: no question, no import, no message. On an empty playlist the same files bring up
the PowerPoint question and all three are imported, so only the empty space below the last row imports.
**Cause.** The only importing `DropArea` starts below the last row (`src/qml/LibraryPanel.qml:418`, `y: detail.contentHeight`),
which is outside the panel once the list is longer than it. Row drop areas are off in a library (`:410`), and in a playlist
`dropOnItem` returns for a drop without a source (`:42`).
**Fix.** One drop area over the whole list for files that are not media, behind the rows; let `dropOnItem` hand such files to
`porter.bring`.
**Test.** The drops above ask about backgrounds and import.
**Confidence: high.**

## F3 (functional, medium). A text animation on text with a soft shadow runs at about 7 frames a second
**ProPresenter.** No source; builds are expected to move smoothly.
**Reproduce.** `render::paintSlide` into a 1920x1080 image, 30 steps of a build, one text box of 215 or 755 characters,
shadow radius 10, offset 6. (Painting measured directly; dropped frames on a live output were not observed.)

| ms per frame | no build | by letter | by word | by line |
|---|---|---|---|---|
| 215 characters, no shadow | 2 | 12 | 11 | 10 |
| 215 characters, shadow | 150 | 148 | 146 | 155 |
| 755 characters, shadow | 130 | 161 | 149 | 131 |

A release build (`-O3`) may be somewhat faster; it was not measured.
**Cause.** `src/core/renderer.cpp:855`: `paintPieces` paints the whole text, blurred shadow included (`:732`,
`fx::blurred`), again for every frame, although the picture does not change during the animation.
**Fix.** Keep `whole` (or the blurred shadow) for the length of the animation, keyed on text and size.
**Test.** With the shadowed slide, frames after the first take about as long as without shadow.
**Confidence: high** for the cost, medium for how visible it is on a fast machine.

## Covered without a finding to report
Run:
- Point 1: a Fluid and an Orb background saved, the first on air, as a slide's background and triggered by clicking the slide,
  exported in a bundle (the .png is inside), duplicate and rename of bin cues, save into a read-only folder (returns nothing,
  offscreen), background window at its minimum size, Tab and Escape in it (Tab does not reach the colour squares).
- Point 2: only the cost of a frame (above).
- Point 3: three files at once (two .pptx, one .txt) dropped on an empty playlist; a deck with a white master, a title, a plain
  text box and a table: white slide, black text, readable on thumbnail and output. In the question, Return did not choose "With
  Backgrounds" (focus was on the dialog; known class of fault, not counted); a click did.
- Point 4: two silent clips and a picture: each end behaviour (positions and what stays on air), next background, loop count 2,
  and a second start of the program reading the media playlist with its settings. Video frames are not drawn offscreen, so the
  looks of the end behaviours and of video to picture transitions were not judged.
- Point 5: at 1280x720, New Presentation and New Playlist: focus, Tab order, Escape.

## Not run
Point 1: relink, delete, smart playlist, inspector effects, crop, rotation, two backgrounds in succession, stage screen, idle
frame timers, quitting with the window open. Point 2: chords, right-to-left, bullets, gradient, fitted, rotated or flipped text,
fast clicks, Previous, clear during an animation, stage screen, themes with a build. Point 3: File menu and playlist menu ways in.
Point 4: stage countdowns with a playing video. Point 5: Return in the dialogs and the other dialogs.

## Repairs
- **F1.** `GeneratedBackground.qml`: a background that makes the clock start again takes its own start from the new time. Test
  `motionBackgrounds` (a fluid after a gap), fails without it.
- **F2.** `LibraryPanel.qml`: in a library the drop area covers the visible list; files dropped on a row of a playlist go in before it,
  or fill the placeholder. `importFiles` takes a place. The slide grid still takes only media. Test `filesDroppedOnTheLists`, fails without it.
- **F3.** `renderer.cpp`, `paintPieces`: the last four painted texts are kept while their pieces move, not those filled with media or a
  background effect. Test `textComesInPieces` (a later frame takes less than half of the first), fails without it.
- Also: Return answers the PowerPoint question; the colours of the background window can be reached with Tab and chosen with Space.
