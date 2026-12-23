# Audit round 35: OpenPresenter vs ProPresenter

Runs: build of the last commit, throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary data.
The remote page was driven in a headless Chrome at 375x812 with touch events (localhost, made-up password, two tabs).
Canvas, inspector, object-list, prop-tile and message clicks and show keys were synthesized; set-up (inserting shapes, geometry,
arrangements, playlists, templates, props) was done by calling functions.

## F1 (functional, high). A prop shown again is removed by the auto-clear timer of its earlier showing
**ProPresenter.** No source looked up. Removing a prop early is a fault in any case.
**OpenPresenter.** The generation that guards the timer is kept in the list of active props (`src/app/props.cpp:224-225`), which
`hide` empties (`:242`). Every new showing after a hide starts at 1 again, so the old timer matches it. Messages keep their
counter apart and do not have this.
**Reproduce.** Prop with Auto Clear 3 s. Click its tile, after 2 s click it (hide) and click it again (show).
**Observed.** Shown at 2.4 s, gone at 3.6 s (checked), 1.2 s after being shown instead of 3 s.
**Why it matters.** A lower third or a notice taken off and put back vanishes on air after a second or so.
**Fix.** A generation counter that survives `hide` (as `m_gen` in Messages).
**Test.** The steps above: still active 2.5 s after the second showing, gone after 3 s.
**Confidence: high** (run). Clear Props and "Single Prop" empty the same list, so the same should happen there (read).

## F2 (functional, medium). Objects cannot be reordered by dragging them in the object list
**ProPresenter.** No source looked up. `docs/SPEC.md` 3.2 asks for a draggable list ([KB]).
**OpenPresenter.** The reorder is done when the row's mouse area is released (`src/qml/EditorView.qml:271-274`), but the area
sits in a `ListView` that takes the drag over (no `preventStealing`), so the release never arrives.
**Reproduce.** Three shapes on a text slide. Press the top row of "Objects", drag it down one, two or three rows, release.
**Observed.** The order is unchanged each time; the list itself bounces (`contentY` goes to -5, -17, -29 while dragging).
**Why it matters.** The list is the way to put one object behind another in the middle of a stack; only the menu commands
are left, one step at a time.
**Fix.** `preventStealing: true` on the row's mouse area, or `interactive: false` while the list does not overflow.
**Test.** The drag above with real events: the row is two places lower; one undo puts it back.
**Confidence: high** (run).

## F3 (functional, low). A playlist template cannot be removed or renamed
**ProPresenter.** A search summary of Renewed Vision's "The Interface" page (learn.renewedvision.com/propresenter/interface) says
templates can be edited and deleted from the "New Playlist from Template" entry; the page itself could not be opened, so this is
weakly sourced. The support article "Creating and Using Playlist Templates" (support.renewedvision.com, 40377194830995) does not say.
**OpenPresenter.** There are only save and new (`src/app/importers.cpp:1884-1906`, `src/qml/LibraryPanel.qml:499`). Saving again
adds "name 2" beside the old one, and a new playlist takes the name of the playlist the template was made from.
**Reproduce.** Playlist "Sunday": Save as Playlist Template twice, then New Playlist from Template ▸ Sunday.
**Observed.** Templates `Sunday` and `Sunday 2`, with nothing to delete either; two playlists both called `Sunday`.
**Why it matters.** A corrected template leaves the wrong one in the menu for good, and last week's "Sunday" cannot be told from
the new one.
**Fix.** A delete (and rename) for templates; number the new playlist's name when it is taken.
**Test.** Delete removes it from both menus; a second "Sunday" is named differently.
**Confidence: high** for the behaviour (run: the two saves and the new playlist; absence of delete by the code).

## U1 (behaviour, medium). After renaming an object the keyboard stays in the hidden name field
**ProPresenter.** No source looked up.
**OpenPresenter.** The end of the rename only hides the field (`src/qml/EditorView.qml:291`); the focus stays in it, and the
editor's keys are off while a text field has the focus.
**Reproduce.** Double-click a row of "Objects", type a name, Return. Press Right twice, Escape, Ctrl+A.
**Observed.** The focus is still the (invisible) field; the object does not move (the same Right after a single click on the row
moves it 1 px), Escape does not deselect, Ctrl+A does not select the objects.
**Why it matters.** Name an object, then nudge it into place: nothing happens until something else is clicked.
**Fix.** Give the focus to the canvas after the rename (also on Escape in the field).
**Test.** The steps above: Right moves the object.
**Confidence: high** (run).

## U2 (behaviour, medium). The phone page's slide buttons show no lyrics
**ProPresenter.** The Remote app shows the slides in a Grid or List view with resizable slides (Renewed Vision,
"ProPresenter Remote App Interface", support.renewedvision.com, 43051104879379); that these are pictures of the slides comes
from a search summary, the article itself does not say.
**OpenPresenter.** A button reads number plus slide label or group name (`src/app/networkapi.cpp:57`).
**Reproduce.** Open the page on a phone-sized screen with "Amazing Grace" selected.
**Observed.** `1 Verse 1`, `2 Verse 1`, `3 Verse 2` ... `7 Ending`. Only the current and next text are shown, above.
**Why it matters.** Whoever leads from a phone cannot tell which of two "Verse 2" buttons holds the line being sung.
**Fix.** Put the first line of the slide's text on each button.
**Test.** The page's buttons contain the first words of their slides.
**Confidence: high** for the page (run), **medium** for ProPresenter.

## Covered without a finding to report
Run:
- Editor: align, distribute, front/back with undo; hide/lock in the list, Delete and arrows on a locked object; colour and
  Title Case on a selected word (the text keeps selection and keyboard after the colour dialog); line spacing typed while
  editing; bullets/numbering on and off with undo; slide background colour and undo; copy an object to another slide, undo, redo.
- Quick Edit of the slide on air (output follows on close, Ctrl+Z puts it back).
- Group change of the live slide in an arranged playlist item (both occurrences change, the live position stays, Right goes on,
  Ctrl+Z restores).
- Playlist in a folder in a folder, one song twice with two arrangements, run with Right from start to end; deleting a listed
  song (item marked missing and skipped).
- Remote page: wrong password (nothing shown), next, previous, tap a slide, second client follows, clear slide, timer
  start/stop/start, message and prop on and off, clear props/messages.
- Message with a text token by double-click and click; editing a prop (adding a shape) while it is on air.

Not run: renaming playlists and folders in the interface, moving folders; a timer message running out; a prop transition seen
frame by frame; hot keys for messages and props (there is nothing to set them with; SPEC 3.1.3 lists props and timers, no
ProPresenter source found, so it is not counted); distribute vertically, forward/backward one step.

## Repairs
- F1: every showing of a prop has a number of its own, so the timer of an earlier showing does nothing (also after Clear Props and
  in single-prop collections). Test: `test_controls`.
- F2: the rows of the object list keep the drag. Test: `shiftDragKeepsTheSelection`.
- F3: + > Delete Playlist Template (to the trash; not covered by a test); the name of a new playlist gets a number when it is taken.
  Renaming a template is left out: save it again under another name. Test: `renamedPresentationStaysInItsPlaylists`.
- U1: after the new name, or Escape, the keyboard is in the canvas. Test: `shiftDragKeepsTheSelection`.
- U2: the buttons of the phone page show the first line of the slide; the API gives the text of each slide. Test:
  `networkApiRefusesBadRequests` (the data and the script; the page was not looked at in a browser after the change).
