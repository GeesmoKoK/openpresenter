# Audit round 50: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform,
temporary data, Linux, Qt 6.10.3. Line numbers are those of the untouched files. Three functional findings and two
UI findings.

## F1 (functional, high). Character spacing is stored and shown while typing, but never drawn
**ProPresenter.** Its editor has a character spacing setting (Renewed Vision, "Using the Presentation Editor in
ProPresenter 7", https://renewedvision.com/blog/?p=214342; seen only as a search summary, not opened).
**Reproduce.** Edit mode, slide 1 of a song, select the text box, Character = 12 (or 60).
**Observed.** The inspector shows the value, the stored RTF has `\expndtw240` and the attribute is set. The canvas, the
thumbnail and the slide picture do not change: `render::slideImage` at 1920x1080 gives text 747 px wide for 0, 12 and 60.
Double-click the box: the letters are spaced while typing, and close up again on Escape. The audience never sees the
spacing (preview and output use the same renderer; the output window itself was not grabbed). Tighten / Loosen
Character Spacing change the same value (read, not run).
**Cause.** Text is laid out on a 72 dpi paint device (`src/core/rtf.cpp:368-373`, `setSlideMetrics`). Measured with a
plain `QTextDocument`, 80 pt, "spaced letters": without that device 711 units, and 1551 with spacing 60; with it 532 both
times. So the device drops absolute letter spacing. Why Qt does so is not established; macOS and Windows were not run.
**Fix.** Keep the letter spacing when laying out on the slide device (for example, apply it in a form that survives the
change of resolution). Check line width, wrapping, shadow and outline copies.
**Test.** The same slide with spacing 0 and 60: `slideImage` text is clearly wider with 60.
**Confidence: high.**

## F2 (functional, medium). A drag with a pause in it needs two Undos
**ProPresenter.** No source. It is a fault by itself.
**Reproduce.** A box at 600,400. Press on it, drag part of the way, hold still for 1.7 s with the button down, drag on,
release at about 699,460. Ctrl+Z once.
**Observed.** The box goes to 650,440 (where the pointer rested), not back to 600,400. A second Ctrl+Z is needed.
**Cause.** `EditorOps::snap` merges "geometry" steps only if they are less than 1500 ms apart
(`src/app/editorops.cpp:492`). `beginGesture` starts a new step at the press, but nothing keeps the gesture as one step.
Resize and rotation go the same way (read, not run).
**Fix.** Between `beginGesture` and the release, merge without the time limit.
**Test.** The steps above: one Undo gives 600,400.
**Confidence: high.**

## F3 (functional, medium). Align and marquee selection ignore an object's rotation
**ProPresenter.** No source.
**Reproduce.** A bar 800x100 at 600,500, rotated 90 degrees (it is seen at x 950-1050, y 150-950). (a) Press Align Left.
(b) Drag a selection rectangle over its visible top end, 900,100 to 1100,300. (c) Drag one over empty slide at 500,450 to
700,650.
**Observed.** (a) X becomes 0 and the visible left edge is at 350, not at the slide edge. (b) Nothing is selected.
(c) The bar is selected although the rectangle does not touch it. The geometry was set by code; align and the marquee
were the operations checked (marquee with real mouse events, align by `EditorOps.align`).
**Cause.** Both use the unrotated rectangle: `src/qml/EditorCanvas.qml:171` and `src/app/editorops.cpp:1643-1644`.
**Fix.** Use the bounding rectangle of the rotated object in both.
**Test.** The steps above: visible left edge at 0; (b) selects the bar, (c) does not.
**Confidence: high.**

## U1 (behaviour, medium). A "Scale Text Down" box is not scaled while it is being edited
**ProPresenter.** No source.
**Reproduce.** Five lines, Text Scaling = Scale Text Down, size 200. The canvas shows all five fitted in the box.
Double-click the box.
**Observed.** The text is drawn at the full 200 pt: the first line is cut off above the canvas and the last is below it,
so they cannot be seen or clicked. Escape brings the fitted picture back.
**Cause.** The editing `TextEdit` is scaled by the canvas zoom only (`src/qml/EditorCanvas.qml:390`); the fit factor of
the renderer is not applied to it (read). Quick Edit was not run.
**Fix.** Give the edit field the renderer's fit factor for boxes that scale.
**Test.** While editing, the last line of such a box lies inside the box.
**Confidence: high** that it happens.

## U2 (behaviour, low). Resizing does not snap
**ProPresenter.** No source.
**Reproduce.** A box at 600,400, 400x200. Drag its right handle to slide position x 1915 (canvas at 52 %).
**Observed.** Right edge at 1913.5; no guide. Moving the box snaps within 6 screen px (11.5 slide units here), so the
same distance snaps on a move.
**Cause.** The handle's `onPositionChanged` never calls `snapAxis` (`src/qml/EditorCanvas.qml:320-336`).
**Fix.** Snap the dragged edges, with Alt turning it off as on a move.
**Test.** The steps above: right edge at 1920.
**Confidence: high** that it happens.

## Covered without a finding to report
- Point 1 (run). Undo and redo pressed more often than there were changes: canvas text editing (40 each), slide notes,
  message text, a prop, two masks, a new theme's slide, the stage editor. Nothing was lost that had not been typed.
  Ctrl+Y in the notes while a slide change could be redone left the slide alone. In the stage editor, Ctrl+Z after
  selecting another layout restored an object in the layout that was no longer in the canvas (its thumbnail stays in the
  list; no source; not reported). Mask and theme changes were made by select all and arrow keys only.
- Point 2 (run): shadow, strike-through, all caps, superscript, tabs, scale down, text over the box edge, on canvas and
  thumbnails; preview and Show view for the overflowing case. Spacing is F1. Shadow is not drawn while typing. Tab
  positions differ by a few px between typing and drawn. The "Lyrics Only" stage thumbnail showed tabbed words with no
  visible gap and all-caps text in lower case (not examined at full size; not reported). Coloured strike-through, scale
  up and columns were not checked.
- Point 3 (run by calling the Bible functions, made-up verses and the KJV sample): verse numbers off, the four reference
  positions, two verses per slide, saving twice (the second gets " 2"), two translations with one long verse (fitted),
  another passage while one is live (the live one stayed). Saving into a playlist was not run: no playlist was selected.
- Point 4 (run): a slide copied and pasted into a presentation of another library keeps its size and words; the slide's
  words are on the system clipboard. An object at 1500,850 pasted onto a 1024x768 slide keeps that place and lies wholly
  outside the slide (no source; not reported). Text pasted into the slide view is known from round 49.
- Point 5 (run, real mouse events): all 8 handles plain, with Shift and with Alt, each undone by one Ctrl+Z (Alt changes
  nothing on a resize); arrows with Shift; marquee. A marquee also selects hidden objects (no source). Ctrl+wheel during
  a drag makes the object jump (rare). Rotation by its handle, the distribute buttons, snap lines while moving and wheel
  scrolling during a drag were not run.

## Repairs
- F1: Qt multiplies the spacing by the whole number document dpi / screen dpi, and 72 / 96 is 0 (read from the behaviour measured
  above and from macOS having 72; Qt's source was not at hand). The screen's font dpi is now 72 everywhere (`QT_FONT_DPI`, set before
  Qt starts and put back for the programs it opens). The interface is sized in pixels. Test: `spacingAndFitOfTexts`.
- F2: from the press to the release all is one step (`beginGesture`, `endGesture`). Test: `draggingAndTurnedObjects` (moving; resizing
  and rotating go the same way).
- F3: align, distribute and snapping use the upright box around the turned object; the selection rectangle must touch the object
  itself. Test: the same (distribute and snapping of turned objects were not run).
- U1: the text field takes the scale of the renderer and follows what is typed, on the canvas and in Quick Edit (not run there).
  Test: `spacingAndFitOfTexts`.
- U2: the edges under a handle snap, unless Alt is held, the object is turned, or a corner keeps the proportions.
  Test: `draggingAndTurnedObjects`.
- Also new, known since round 2: slides are reordered by dragging (SPEC 1.5). Test: `slidesMoveByDragging`: the start of the drag
  and the drop apart, since there is no system drag offscreen. The whole drag was run by hand of a script, on a separate Wayland
  display with a simulated mouse: six in a row, each saved in the right order. The drag belongs to an item that outlives the slides,
  which are made anew by the drop.
