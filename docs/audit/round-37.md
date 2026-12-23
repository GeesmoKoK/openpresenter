# Audit round 37: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy, `-Os`, only `openpresenter` and `test_e2e`, to fit the disk quota), throw-away functions in a
copy of `tests/test_e2e.cpp`, offscreen platform, temporary data, silent pictures only. Where clicks and keys are named below they were
synthesized; the rest of the set-up was done by calling functions.

## F1 (functional, medium-high). Renaming a theme silently takes it off Looks and Messages
**ProPresenter.** A theme is renamed from the Theme menu (Renewed Vision support article 34551484745875, "Guide to Using Themes", read as
a search summary) and a Look picks an alternate theme per screen (same article). That the link survives a rename has no source.
**OpenPresenter.** `Themes::rename` (`src/app/themes.cpp:105-118`) moves the folder and updates only the default theme. A Look stores the
theme's file path (`src/app/screens.cpp:699-706`); when it is not there `themeOf` returns "" (`:656-661`). A message stores the theme's
name (`src/app/messages.cpp:326-333`, looked up at `:103-120`).
**Reproduce.** Theme "Big". Give it to a screen in the live Look and to a message (Lower Third slide). Open the theme editor, ... >
Rename Theme…, type "Large", Return (menu, keys clicked). Show a slide and the message.
**Observed.** Before: `lookLayers(...).theme` = `.../Themes/Big/Theme#2` for the Look and the live Look; message theme "Big". After: both
Looks give "", the message still says "Big", and on air it is drawn in the default style (its line sits about 10 px lower in the 191 px
high preview than with the theme). No warning.
**Why it matters.** Tidying a theme's name changes what the audience screens look like next Sunday.
**Fix.** In `rename`, rewrite the Looks' paths and the messages' template names, as is done for the default theme.
**Test.** The steps above: Look theme and message theme resolve to "Large".
**Confidence: high** for Looks and Messages (run). The saved Bible theme is also kept as a path (`src/app/bible.cpp:628`): read, not run.

## F2 (functional, medium-high). Ctrl+Z after deleting a media cue leaves it deleted and undoes a slide edit instead
**ProPresenter.** No source found on undo of a Media Bin delete. Undoing an unrelated edit is a fault in any case.
**OpenPresenter.** `command("undo")` of the Media Bin returns false (`src/qml/MediaBin.qml:64-72`), so the main window hands Undo to the
slide grid (`src/qml/Main.qml:51`). `MediaPlaylists` keeps no undo of its own.
**Reproduce.** Duplicate a slide of a song. Media playlist "Loops" with two pictures: Ctrl+click one, Delete, Ctrl+Z.
**Observed.** Cue gone after Delete (`["red"]`); after Ctrl+Z it is still gone, and the song went from 7 cues back to 6: the duplicate was
undone, with the keyboard still in the Media Bin.
**Why it matters.** The operator's reflex to get the cue back silently damages the song, perhaps the one on air next.
**Fix.** At least: while the bin has the focus, Undo does not reach the slides. Better: undo for bin removal.
**Test.** The steps above: the song keeps 7 cues.
**Confidence: high** (run; the slide was duplicated by calling the function, the rest clicked and typed).

## F3 (functional, low-medium). An empty or binary .txt is imported as a song without a word
**ProPresenter.** No source.
**OpenPresenter.** Any `.txt` goes through `fromSongText` and is saved, with no check of the content (`src/app/importers.cpp:1560-1565`),
so it never reaches the list of failed files.
**Reproduce.** Import an empty `empty.txt` and a `binary.txt` of 4000 non-text bytes.
**Observed.** `empty` and `binary` appear in the library. In the same run a truncated `.probundle`, a non-zip `.pptx`, and damaged `.pro`
and `.pro6` files made nothing (by the code they are then listed under "Import Failed"; the dialog itself was not looked at).
**Why it matters.** A damaged download looks imported and is found to be empty or garbage in the service.
**Fix.** Count an empty text, or one with NUL or many control characters, as failed.
**Test.** Both files are reported and add no presentation.
**Confidence: high** (run through `importFiles`, the function the file dialog calls; the dialog was not driven).

## U1 (behaviour, low-medium). The Stage Editor says "None" for a timer object after the timer is renamed
**ProPresenter.** A stage layout object is linked to a chosen timer (Renewed Vision support article 360053250613, search summary). What a
rename does has no source.
**OpenPresenter.** The box finds its entry by the name stored when it was chosen (`src/qml/StageEditor.qml:228`, value from
`src/app/stage.cpp:381`); the drawing itself goes by id first, so the stage still shows the timer.
**Reproduce.** Timer "Sermon", timer object set to it, rename the timer "Preach".
**Observed.** Box: "Sermon" before, "None" after.
**Why it matters.** The operator thinks the layout lost its timer and edits a layout that works.
**Fix.** Give the current name of the linked id to the box (select by id).
**Test.** After the rename the box reads "Preach".
**Confidence: high** (run; set and renamed by calls, box read in the open editor). With two timers of one name the box would show the
first: read, not run.

## U2 (behaviour, low). A stage clock format with "ap" draws "PMp", and date letters are drawn as typed
**ProPresenter.** The System Clock object can show the date, change the time format and use 24 hours (support article 360053250613,
search summary).
**OpenPresenter.** The typed text has every "a" replaced by "AP" and goes to `QTime::toString` (`src/app/stage.cpp:789`).
**Reproduce.** Stage Editor > clock object > Format: type each value, Return.
**Observed.** `h:mm ap` -> "6:08 PMp"; `dddd h:mm` -> "dddd 18:08"; `HH:mm` -> "18:08".
**Why it matters.** `ap` is the usual lower-case spelling; the fault is visible only on the stage screen.
**Fix.** Replace only a lone "a" (not one that begins "ap"), and format with `QDateTime` so day and month letters work.
**Test.** The three strings.
**Confidence: high** (run, field clicked and typed).

## Covered without a finding to report
Run:
- Stage: a 12-line text in the Lyrics Only layout shrinks to fit (picture looked at).
- Themes: duplicate, new, delete by menu clicks (delete asks nothing and Ctrl+Z does not bring the theme back; it goes to the trash).
- Media: Ctrl then Shift selection ("2 selected"), Inspector opened from the selection; a smart playlist refuses Delete.
- Macros: a macro run by an assigned key (F9) that clears and then runs another macro which shows a message: both, in order.
- Message text changed while on air: the screen follows.
- Bundle exported and imported again: a second presentation "… 2", nothing missing or rejected reported.

Not run: editing a stage layout while a stage screen shows it, stage timer colours near the end (read only), chord chart, theme slide
rename and a theme changed after it was applied, undo in the theme editor, media rename, filter, loop and stop behaviour, Inspector
changes on several cues, reordering macro actions in the editor, printing, PowerPoint import of a good file, text import of a good
file, cancelling an import.

## Repairs
- F1: Looks (also the live one), messages and the saved options of the Bible follow a theme that gets another name. Test:
  `alternateTheme`.
- F2: Undo in the Media Bin puts back the last cues removed there. When a presentation was changed since, Undo is for the slides
  again. There is no redo for it, and moving or duplicating cues still has no undo. Test: the drag and delete test of the bin.
- F3: a text file that is empty or not text is reported as failed. Test: `pro6PlaylistFiles`.
- U1: the Stage Editor shows the name the linked timer has now. No test.
- U2: "ap" and "a" both work, and a clock can show the date. Test: `alternateTheme`.
