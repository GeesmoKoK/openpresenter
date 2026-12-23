# Audit round 26: OpenPresenter vs ProPresenter

Runs: copy of the program, fresh copies of the demo workspace, invisible Wayland display of 1280x720, JavaScript through
`--eval`, pictures looked at. Unlike earlier rounds, mouse clicks, keys and the wheel were synthesized inside the program
(Qt's `TestCase` from QML); objects were set up and selected by calling the functions.
Areas: tool windows at small sizes, several objects in Edit mode, builds in a show, Bible with two translations, print,
search.

## F1 (functional, high). With several objects selected, clicking through the inspector's number fields piles them up
**ProPresenter.** No source found. Objects that move when nothing was typed are a fault in any case.
**OpenPresenter.** A number field shows the first selected object's value and commits it when it loses the keyboard,
changed or not (`src/qml/EditorInspector.qml:95-100`). `setProp` writes that one value to every selected object
(`src/app/editorops.cpp:922-923`).
**Reproduce.** Edit mode, a slide with three objects at (100,100), (600,300), (1300,700). Select all, open the Shape tab.
Click in X, then click in Y, type nothing, press Tab.
Observed: after the click on Y all three have x=100; after Tab all three are at (100,100), one on top of the other.
Typing a value does the same for that property: X=50 gave all three x=50. A field left with the keyboard in it also wrote
its width to all three (400 became 300).
**Why it matters.** A look at a value destroys the layout of the slide. Undo takes one step for each field passed.
**Fix.** Commit only when the text was changed. For X and Y on several objects, move them by the difference (or show the
field empty when the values differ).
**Test.** Three objects selected, focus and leave X, Y, W, H: no geometry changes and no undo step.
**Confidence: high** (run with real clicks and keys).

## F2 (functional, high). With USFM Bibles, "+" on a second translation can put another translation on the screen
**ProPresenter.** No source looked up. Showing a translation that was not chosen is a fault in any case.
**OpenPresenter.** `loadData` makes the abbreviation from the name (`src/app/bible.cpp:295`), but for a USFM file the name
is only set afterwards, from the file name (`src/app/bible.cpp:304`). Every USFM translation therefore has the
abbreviation "". The second translation is stored and looked up by abbreviation (`src/qml/BibleView.qml:56-59`,
`src/app/bible.cpp:610`).
**Reproduce.** Three USFM files in `Bibles/`: KJVT (current), WEBT, ZZZT, John 3:16 with different text in each. Bible
mode, press "+" on ZZZT, show "John 3:16".
Observed: WEBT and ZZZT are both ticked; the slide on air has KJVT and **WEBT**, not ZZZT. The reference reads
"John 3:16 , " and the presentation is named "John 3:16-18 ()".
**Why it matters.** The congregation reads a translation the operator did not pick, and no slide says which one it is.
**Fix.** Take the name from the file before making the abbreviation.
**Test.** Three USFM files: the abbreviations differ, only the chosen one is ticked and shown, the reference names it.
**Confidence: high** (run; the "+" button's `clicked` signal was raised by script, it shows only under the mouse).

## F3 (functional, medium). A locked object is moved and resized from the inspector
Listed as a side note in round 24, not repaired; now run through the fields themselves.
**ProPresenter.** No source found for what a lock forbids there.
**OpenPresenter.** The X, Y, W, H fields stay enabled for a locked object, and `setElementProp` does not look at the lock
(`src/app/editorops.cpp:933-937`), while dragging, nudge, align, distribute and delete respect it.
**Reproduce.** Lock a rectangle at (600,300) 300x200, select it, Shape tab, type 900 in X and 50 in W.
Observed: it is at (900,300) 50x200 and still locked. With everything selected, X=50 moved it too.
**Why it matters.** The lock is there to protect a logo or a background box, and F1 reaches it as well.
**Fix.** Skip locked objects for geometry and rotation, and disable those fields when only locked objects are selected.
**Test.** Typing in X, Y, W, H, Rotation leaves a locked object where it was.
**Confidence: high** for the behaviour (run with real clicks and keys).

## U1 (behaviour, low). Screens window at its smallest size: "Done" does nothing
**OpenPresenter.** The window allows 900x520 (`src/qml/ScreensWindow.qml:10`). The button row of the middle column is wider
than the column and runs under the inspector (330 wide, `src/qml/ScreensWindow.qml:185`), which lies on top of it.
**Reproduce.** Open Screens, resize to 900x520, click "Done" (drawn at x=608).
Observed: "Done" and the end of "Open Windowed Output" stand in the inspector's column; the click does not close the
window. At 960x600 the same; at 1040x640 and at the default 1120x680 it closes.
**Fix.** Raise the minimum width or let the buttons wrap or shrink.
**Test.** At the minimum size every button of the row lies inside its column and "Done" closes.
**Confidence: high** (run with a real click).

## U2 (behaviour, low). Settings pages stop scrolling 16 px before their end
**OpenPresenter.** The page's column starts at y=16, but the scrolled height is the column's height alone
(`src/qml/SettingsWindow.qml:63-66`).
**Reproduce.** Settings at its minimum height 480, Groups, scroll to the very end. Observed: of the 26 px "Add" button
10 px show. Import: the column ends at y=495, the scrolled height is 479 for a view of 480, so it does not scroll at all
and "PowerPoint: import slide backgrounds" is cut.
**Fix.** Give the ScrollView a `contentHeight` of the column plus its margins.
**Test.** Scrolled to the end, the last control of every page lies inside the window.
**Confidence: high** (run).

## Covered without a finding to report
Run:
- Small sizes: Screens, Looks, Masks, Settings (every page), Calendar (empty), Macros editor, Clear Groups, Print,
  Transitions, Test Patterns, Key Mappings, Search, Capture (not started), Workspace Import (first page), Props Editor
  (held at 1278x680 by the compositor). Apart from U1 and U2, nothing cut or overlapping in what was seen.
- Several objects: distribute horizontally, bring to front, send backward, dragging three selected objects together.
- Three On Click builds: Next shows one more each time on the audience picture, then the next slide; the stage picture
  shows the whole text of the slide from the start.
- Two translations (WEBT ticked beside KJVT) on the slide; print PDF at 6 and 1 per page of a song with its own
  arrangement follows the arrangement; Quick Search lists the same song in both libraries with the library's name.

Read only: nothing further.

## Side notes (not counted)
- There is no group or ungroup for slide objects, and no resize handles with several selected (the second noted in
  round 25). ProPresenter's behaviour not confirmed: the search found no article.
- Previous from the slide after a slide with builds shows that slide with all builds hidden again. No source for what
  ProPresenter does.
- The mouse wheel over a number field changes the value (one notch over Y moved the objects by 1 px), so scrolling the
  inspector over a field can edit the slide.
- Tables: the program has no table object (PowerPoint tables arrive as text); not run.
- Not covered: Props Editor with a prop selected, Workspace Import's later pages, Calendar with events, a long two-translation
  verse.

## Repairs
- F1: a field of the inspector writes only what was changed in it. X and Y move several objects together, by the same distance;
  W, H and rotation still give all of them the same value. The wheel changes a field only while it has the keyboard.
  Test: `inspectorFieldsLeaveObjectsAlone` (not the wheel).
- F2: a translation without a name takes its abbreviation from the file name, and equal abbreviations get a number.
  Test: `bibleTranslationsAreToldApart`.
- F3: position, size and rotation of a locked object cannot be changed in the inspector. Test: the same as F1.
- U1: the Screens window is at least 1040 wide. U2: Settings pages scroll to their end. Test: `smallWindowsReachTheirLastControl`
  (Groups page and those already made).
