# Audit round 57: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions `r57text` (in a copy of `tests/test_core.cpp`) and `r57d`
(in a copy of `tests/test_e2e.cpp`), offscreen platform, temporary data, Linux. The run was cut short by a deadline: points
2, 3 and 4 were not run. Line numbers are those of the untouched `src/` files. One functional fault, no UI difference.

## F1 (functional, medium). Text filled with Background Blur or Color Invert is invisible while its text animation runs
**ProPresenter.** No source; text is expected to be seen while it builds.
**Steps.** A text box on a slide with a background colour; inspector, Text, Fill: Color Invert (or Background Blur). Build tab,
Build In, choose a Text animation (letters or words). Put the slide on air.
(Run: the slide built in code with Color Invert and painted by `render::slideImage` at several points of the animation; the
inspector and a live output were not driven. Background Blur was not run; it goes through the same code.)
**Observed.** At rest the text is readable. With the animation at 0.5 (slide, by letter) and at 0.999 (type and fade, by letter
and by word) the frame holds only the background: no letter at all (about 2900 of 960x540 pixels differ from the finished
slide, that is the whole text). By the code, the text would appear all at once when the build ends.
**Cause.** `src/core/renderer.cpp:867`: `paintPieces` paints the text into a new transparent layer; for these two fills
`paintText` (`:740`) takes its picture from `behind()` (`:508`), which reads what is already painted on the painter's device,
here the empty layer. Blur or inverse of nothing is transparent.
**Fix.** Let `behind()` read the slide's painter (hand it through to the layer, as `paintFill` does with `under`).
**Test.** A frame at 0.999 of such a build differs from the finished slide in no more pixels than a colour-filled text does.
**Confidence: high.**

## Covered without a finding to report
- Point 1 (painted frames only): by letter and by word with chords, Hebrew text, a numbered list, gradient text, text fitted
  to its box, a box rotated 35 degrees, a box flipped both ways and text overflowing its box. Apart from F1 the end of the
  animation matches the finished slide (rotated and flipped: small differences, not visible in the picture).
- Point 5: at 1280x720, 20 dialogs of the main window opened by calling `open()` (not by their menus): initial focus, six Tabs,
  Escape, Return. Escape closed all of those. Return left open only questions with several buttons (known), Print, Font and
  Arrangement Manager; nothing counted. Tab stayed inside these dialogs. Two further dialogs that did not take focus or Escape
  ("Reset all settings?", "Clean Up Media") were opened without their own window and are not counted.

## Not run
Point 1: several clicks fast, Previous, clear during an animation, stage screen, themes with a build, undo in the editor.
Point 2: all. Point 3: all. Point 4: all. Point 5: the dialogs of the tool windows, and dialogs opened through their menus.

## Repairs
- **F1.** `renderer.cpp`: letters filled with an inverted or blurred background come in whole, with the build's own effect. No test of its own.

## Part 2: faults found by reading the code

Six reviewers read saving, live operation, the editor, network and capture, imports, and the panels; nothing was run by them. Repaired:

- `Prefs::syncDirs` stamped copies with the time of the copy, so an old version synced later replaced a newer edit. Copies now keep
  the time of the edit. Test `syncKeepsTheLastEdit`.
- `DocStore::renamed` forgot that a presentation was waiting to be saved again.
- Failed saves of playlists and control documents were never tried again: `Notifications::saved` takes a function that does. Test `failedSaveIsTriedAgain`.
- A damaged Groups or Labels file was written over without a word: it is kept aside, and failed saves are told.
- A presentation outside the watched library, changed meanwhile by another program, was written over by the next save here: that
  version is kept beside it. Test `savingKeepsWhatAnotherProgramWrote`.
- `App.clearAll()` left timelines running. Test `clearAllStopsTheTimeline` (also: a timeline no longer clears audio it did not start).
- A video ending by itself counted as Clear Media and cancelled delayed media.
- Text styles were applied in alphabetical order, so the outline lost its colour and the underline its look. Test `pastedStyleKeepsItsLooks`.
- The selection survived an undo on another slide and the deletion of the slide.
- A `.pro6` file cut short came in as far as it went without a word: it says so now, and one without any slide fails.
- Panel lists went back to their top on every change: `KeepPlace.qml`.
- Names typed and not confirmed were lost on a click on another item (Looks, Clear Groups, stage editor); Undo in the stage editor
  left another object selected.
- All output windows were made again when one changed: `ScreensOutputs.qml` keeps a list by screen and output.
- Quitting right after Stop did not wait for the recorder.
- The phone page made its timer buttons again every second.
- Bible zip with several translations; OSIS headings inside verses; text of ProPresenter 4 and 5 (format from memory, no real file
  tried); lines of chords in brackets taken for headings. Tests in `test_library`.

Without a test of their own: lists, typed names, output windows, capture, phone page, video ending by itself, zip of Bibles.

Not repaired: a camera that is unplugged and plugged in again does not come back by itself (needs a real one to try); joining
two slides in Reflow drops their other text boxes (Undo brings them back).
