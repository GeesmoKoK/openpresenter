# Audit round 42: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary
data. Where clicks and keys are named they were synthesized; the rest was done by calling functions.

## F1 (functional, medium-high). With the Calendar left open, an event that has run still shows as next, and Skip Next skips that past time
**ProPresenter.** No source found on how its calendar list refreshes or on skipping one occurrence.
**OpenPresenter.** `CalendarSchedule::check` only emits `startsChanged` after an event fires (`src/app/schedule.cpp:214`), while the
`events` property is notified by `calendarChanged` (`src/app/schedule.h:20`). Skip Next excludes the `next` the window holds
(`src/qml/CalendarWindow.qml:93`).
**Reproduce.** Calendar enabled, an event repeating every day, a few seconds ahead. Open the Calendar and wait for it to run.
Click "Skip Next".
**Observed.** The event fired once. The row still read `Next: 2026-12-23 19:34` (the time just run); the real next was
`2026-12-24 19:34`. After the click the row read `Next: 2026-12-24 19:34`: tomorrow's run is still scheduled. A one-time event
that had run also stayed "Next: ..." instead of "Past".
**Why it matters.** The operator believes the next service's automatic start is cancelled, and it is not.
**Fix.** Emit `calendarChanged` in `check` when something fired; have Skip Next compute the next occurrence when clicked.
**Test.** After `check` passes an event's time, the open row shows the following date; Skip Next then excludes that one.
**Confidence: high** (run, Skip Next clicked).

## F2 (functional, medium). An all-caps text box loses "All Caps" when it is filled after having been empty
**ProPresenter.** No source on this case.
**OpenPresenter.** Capitalization is an attribute spread over the characters on load. An empty document has none to carry it
(`src/core/rtf.cpp:521`, `from == to` returns; `:540`), so the typed text has no capitals mark and `store` writes 0 (`:589`).
**Reproduce.** "Chords With No Words", second slide (All Caps). On the canvas: select all, Delete, Escape, Ctrl+S. Back in Show,
open the slide again, select all, type "amazing love", Escape, Ctrl+S.
**Observed.** Saved capitalization: 1 before, 1 when emptied, **0** after retyping. Also on a blank slide of the same PP7 file:
typing one letter removed `capitalization: CAPITALIZATION_ALL_CAPS` from the saved file. Control: select all and type over,
without committing an empty box, keeps 1.
**Why it matters.** A blank slide filled during rehearsal comes out in lower case, unlike the rest of the song.
**Fix.** Give an empty document the box's capitalization (on the block's char format), or keep the attribute while no character
has set another.
**Test.** Empty an all-caps box, reload, type: capitalization stays 1.
**Confidence: high** (run, typed on the canvas).

## F3 (functional, medium-low). A message can only use the first slide of a theme
**ProPresenter.** Its Messages have a Theme control that sets the formatting (learn.renewedvision.com/propresenter/interface,
read as a search extract). No source found that says whether a particular theme slide can be picked.
**OpenPresenter.** The drop-down lists theme names only and always stores slide 0 (`src/qml/MessagesPanel.qml:159`), although the
file format and the drawing code honour a slide index (`src/app/messages.cpp:116`).
**Reproduce.** Make a theme (it has Lyrics, Title and Text, Lower Third). Messages > the message > its settings > Theme.
**Observed.** Choices: "Default (lower third) | Church". With "Church" the message "Car lights on" is drawn in the Lyrics layout,
centred in the middle of the screen. "Lower Third" cannot be chosen.
**Why it matters.** Using one's own theme turns a lower-third notice into text across the middle of the service picture.
**Fix.** List "Theme ▸ slide" (or a second drop-down).
**Test.** Choosing the Lower Third slide draws the message at the bottom.
**Confidence: high** for the behaviour (run: list read, choice made by calling the control, output picture looked at); low for
the difference from ProPresenter.

## U1 (behaviour, medium). After "Reset All Settings…" the settings window still shows the old choices
**ProPresenter.** No source.
**OpenPresenter.** Check boxes and number boxes follow `prefsRev`; drop-downs and text fields do not
(`src/qml/SettingsWindow.qml:41` and `:50`). The audio device and sync folder rows (`:193`, `:224`) are written the same way
(read only).
**Reproduce.** Settings > Import, Foreground: "Stretch to Fill". General: type "777" in a text field (CCLI number). Advanced >
"Reset All Settings…" > confirm. Look at both again.
**Observed.** The stored settings are gone (Foreground back to the default "Scale to Fit", CCLI number empty), but the page still
shows **"Stretch to Fill"** and **"777"**. Leaving that text field again would store the old value (read, not run).
**Fix.** Make `Choice` and `Field` depend on `prefsRev`, as `Check` does.
**Test.** After Reset the drop-down reads the default and the field is empty.
**Confidence: high** (run; choice by keys, buttons clicked).

## U2 (behaviour, low). Screens window: the first click on another screen after typing a name does not select it
**ProPresenter.** No source.
**OpenPresenter.** The press moves focus out of the Name field, which renames the screen; the screen list's model is built anew
(`src/qml/ScreensWindow.qml:78`) and the pressed row is destroyed before the release.
**Reproduce.** Two audience screens. Screen tab of the first: type a new name, then click the second screen in the list.
**Observed.** After the press: name saved, pressed row gone. After the release: the first screen is still selected. A second
click selects. Control without typing: one click selects.
**Why it matters.** The inspector still edits the old screen while the operator thinks the other one is chosen.
**Fix.** As in the Calendar list: take focus first and keep the id, or do not rebuild the rows on a rename.
**Test.** One click after typing selects the second screen and the first has the new name.
**Confidence: high** (run, typed and clicked).

## Covered without a finding to report
Run:
- Screens: rename by the Name field (goes to the right screen), empty name refused, edge blend screen added (3600x1080), width of
  its second output changed (both outputs 1280, screen 2400x720).
- Calendar: a one-time and a daily event firing with the window open (F1).
- PP7 files: one letter typed on the canvas and saved, protobuf compared. Come Thou Fount and Amazing Grace: only the text, its
  attribute ranges (end 61 -> 62) and the dates changed. Chords With No Words: F2. Feature Test: the probe could not enter text,
  so nothing was proved (saved file unchanged).
- Large library (515 documents, playlist of 150) against 15 documents and 15 items: start to first frame 1.03 s vs 0.99 s; adding
  the items 309 ms in all; open playlist 74 vs 56 ms; select a song 54 vs 55 ms; Right x40 mean 19 vs 13 ms, worst 175 vs 136 ms;
  wheel on the slides worst 31 vs 26 ms; one search call 4 ms (plus its 150 ms delay). Nothing over 200 ms per action.
- Settings: CCLI number and port typed, window closed with the cursor in the field: stored. Restarting the program with the same
  folder and checking that each setting acts: **not run**.
- Two windowed outputs, 1280x720 and 1024x768, slide layer off and a mask on the second, square media: pictures as expected
  (media scaled to fit on both, lyrics only on the first, mask cropping the second).

Not run: theme editor add/delete/duplicate with undo; lyrics import on a song in a playlist with an arrangement; removing or
adding a screen by its menu, mirrored and grouped screens, a screen in use by a Look; editing and deleting calendar events in
this round; notes, hot keys, transitions, multi-track audio, playlist folders and unknown fields in PP7 files after an edit;
media scaling options other than the default.

## Repairs
- F1: when the time of an event passes, its list is told, also while the calendar is off; Skip Next then skips the next one. Test:
  `calendarShowsWhatHasRun` (the notice; Skip Next in the window was not clicked again).
- F2: an empty text box gives its capitals to what is typed. Test: `emptyTextKeepsItsCapitals` (whole box; a capitals range inside
  a box is not kept when all of its text is deleted).
- F3: the message's Theme lists every slide of a theme ("Church ▸ Lower Third") and stores which slide it is, so it stays with it.
  Test: `messagesTakeAThemeSlide` (by calls; the drop-down itself was not clicked).
- U1: drop-downs, text fields, the audio device and the sync folder follow the stored values. Test:
  `openSettingsFollowTheirValues` (values set from outside, the way Reset does; the Reset button itself was not run).
- U2: the rows of the screen list stay when a screen changes. Test: `oneClickSelectsAnotherScreen`.
