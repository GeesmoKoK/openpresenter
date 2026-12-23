# Audit round 49: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform,
temporary data. Line numbers are those of the untouched files. Two functional findings and one UI finding.

## F1 (functional, high). Pasting formatted text that names no colour stores it black: the audience sees nothing
**ProPresenter.** Its shortcut list has a separate "Paste and Match Style"
(https://support.renewedvision.com/hc/en-us/articles/360042123293, as cited in round 48; not opened this round). No source
says what a plain paste does with text that has no colour. Black on black is a fault by itself.
**Reproduce.** Clipboard with HTML `<p>Amazing <b>grace</b> how sweet</p>` (plus the same as plain text). Trigger a slide
with white text, right-click > Quick Edit…, Ctrl+A, Ctrl+V, Escape.
**Observed.** In the Quick Edit window the pasted words are white. After closing: the thumbnail and the preview are black.
The stored RTF has `{\colortbl;\red0\green0\blue0;}` and `\cf1` on all three runs (72 pt and Arial are kept). The stage
layouts still show the words, so only the audience loses them.
**Reproduce (canvas).** The same with a longer HTML (coloured heading, list, table), Ctrl+A, Ctrl+V in the text box, Escape.
**Observed.** List and table text is white while editing; after Escape only the word that had an explicit red colour is
visible. Also: the bullets and table lines shown while editing are not stored (the items become plain paragraphs, with one
empty paragraph before the last line). Emoji, Hebrew and Arabic were stored intact.
**Cause.** `pasteText` inserts the HTML fragment as it is (`src/app/editorops.cpp:947`); runs without a foreground are
drawn white by the TextEdit (`color: "white"`) and written as black by the RTF store. The last step is inferred from the file.
**Fix.** After inserting HTML, give every inserted run without a foreground the colour of the text it replaces.
**Test.** Paste HTML without colours over white text: the stored colour is white, and the output is not black.
**Confidence: high.**

## F2 (functional, medium). Slide notes being typed are lost on Ctrl+Shift+N
**ProPresenter.** No source. It is a fault by itself.
**Reproduce.** Edit mode, slide 1, note `old` (saved by clicking the thumbnail). Click the notes field, Ctrl+End, type
` wait for the choir`, press Ctrl+Shift+N (Presentation > New Slide). Click slide 1 again.
**Observed.** The new slide is added and the field empties. Slide 1 has `old`; the typed words are on no slide.
In a first run on a slide without notes, `band` was lost the same way, and Ctrl+Z did not bring it back.
The "+" button, the Show button and Ctrl+S kept the typed note.
**Cause.** Notes are stored only in `onEditingFinished` (`src/qml/EditorView.qml:396-397`). The shortcut changes the slide
while the field still has the keyboard; the binding then replaces the typed text with the new slide's notes before it is
stored (inferred from the order seen).
**Fix.** Before the editor changes slide, leave the notes field (or store its text for the old slide). The Presentation
notes box in the inspector is built the same way (`src/qml/EditorInspector.qml:719-720`, read only, not run).
**Test.** The steps above: slide 1 has `old wait for the choir`.
**Confidence: high.**

## U1 (behaviour, medium). With a line height other than 1, the text moves when editing starts and ends
**ProPresenter.** No source.
**Reproduce.** Two-line slide, Edit mode, Line / Paragraph > line height multiple 1.8. Select the box, press Return
(start typing), then Escape. 1600x960 window, canvas at 52%.
**Observed** (screen rows of the two lines, shown -> editing):
- middle: 445-478, 552-595 -> 406-439, 499-559
- bottom: 589-622, 696-739 -> 550-583, 657-700
- top: 301-334, 408-451 -> 262-295, 369-412

So while typing, the text is 39 screen px (about 75 slide px) higher than on the output; the operator cannot place it by
what is seen. With multiple 1.0 the first line differs by 1 px.
**Cause.** The renderer turns a proportional line height into a fixed one (`src/core/renderer.cpp:368-382`); the canvas
TextEdit (`src/qml/EditorCanvas.qml:383`) keeps Qt's proportional one. That this explains the whole offset is inferred.
**Fix.** Give the editing document the same line-height treatment as the drawn one, or shift the TextEdit by the difference.
**Test.** Multiple 1.8: the first line's top is the same before and during editing, within a few pixels.
**Confidence: high** that it happens.

## Covered without a finding to report
- Point 1 (run). Quick Edit with two text boxes: Ctrl+Z six times kept the text; Tab types a tab into the box (it was
  stored and went live), Shift+Tab goes to Done; closing updated the live slide. No source for what Tab should do.
  Group menu with 40 rows, arrows: with keys 300 ms apart the highlight stayed on screen; 30 ms apart (about auto-repeat)
  it trailed off screen until the keys stopped. 60 rows were run only at 30 ms. All global groups deleted and then the
  live slide deleted: the output stayed and Right went on. A look with a lower-third theme on the second of two screens:
  correct; with alpha (a keyed LayerStack grabbed, not a real alpha output) only the half-transparent box was opaque.
- Point 2 (run): Reflow, 25 undos and 25 redos gave back exactly the old and the typed text. Not run: message text
  (the field was not reached), prop, mask, theme slide. The stage editor run was inconclusive (the test set the selected
  layout by code).
- Point 3 (run): slide copied in one song and pasted in another; after other text had been copied elsewhere, Ctrl+V in
  the slide view still pasted the old slide, and text alone pasted there does nothing (no source; not reported). Not run:
  between two libraries, copying a slide into a text field.
- Point 4 (run): mixed sizes and colours, outline, underline, bottom alignment: thumbnail, preview and static canvas
  agreed. Strike-through, shadow, scale to fit, columns and tabs were not checked.
- Point 5 (run, made-up verses): a range over two chapters; a very long verse was shrunk to fit; changing the
  translation while live changed the live text and kept the verse. `John 1:1, 3` and `John 1:1; John 2:1` are answered
  "was not found" (no ProPresenter source for several passages). Not run: verse numbers off, reference positions, saving
  as a presentation, two translations on one slide.

## Repairs
All three tests fail without their repair.
- F1: pasted text without a colour, a size or a font takes those of the letters it replaces (`pasteText`, used by the canvas and
  Quick Edit). A colour that is given is kept, black too: Paste and Match Style is for that. The bullets and tables of a document
  are still not kept. Test: `undoAndPasteInTheText` (canvas; colour only).
- F2: every command of the editor that changes the slides ends the typing first. That covers the presentation's notes as well
  (not run). Test: `notesStayWhenAnotherSongIsChosen`.
- U1: the text field is moved to where the first line is drawn, on the canvas and in Quick Edit (`textShift`). Paragraphs with
  different line heights in one box can still move a little. Test: `undoAndPasteInTheText` (canvas; 1.0 and 1.8, within 4 px).
