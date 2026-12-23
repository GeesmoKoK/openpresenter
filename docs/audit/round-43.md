# Audit round 43: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary
data. Clicks and keys named in the findings were synthesized; the rest was done by calling functions.

## F1 (functional, medium-high). After a theme slide is duplicated, a message gets another theme slide than the one chosen
**ProPresenter.** Theme slides are added and managed in the Theme Editor's slide navigator (support.renewedvision.com, "Guide to
Using Themes in ProPresenter", search extract). No source found on picking a theme slide for a message.
**OpenPresenter.** A duplicated slide is appended to the end of the cues and only placed by the group order (`SlideOps::insertCue`,
`src/app/slideops.cpp:72`). The theme's slide list is built in cue order (`src/app/themes.cpp:46`), the theme file is written in
group order (`src/core/themedoc.cpp:47`), and a message reads the file by the list's index and stores that slide's id
(`themeSlide` and `Messages::setTheme`, `src/app/messages.cpp:104` and `:328`).
**Reproduce.** New theme (Lyrics, Title and Text, Lower Third). Theme Editor: right-click the first slide > Duplicate, Ctrl+S.
Messages > a message > Edit > Theme > "New Theme ▸ Lower Third". Show.
**Observed.** List: `Lyrics, Title and Text, Lower Third, Lyrics`; file: `Lyrics, Lyrics, Title and Text, Lower Third`. Choosing
"Lower Third" took file slide 2, **Title and Text**: the message is drawn at the top left of the screen. Choosing "Title and Text"
took **Lyrics**. The drop-down still shows the name that was chosen.
**Why it matters.** A lower-third notice lands across the top of the service picture while the panel says "Lower Third". The wrong
slide's id is stored, so it should stay wrong after a restart (read, not run).
**Fix.** List theme slides in `pro::slidesInOrder` order and index the same way wherever a theme slide is taken by number (or keep
the cues in that order).
**Test.** After duplicating slide 1, choosing "Lower Third" gives the Lower Third slide.
**Confidence: high** (run; slide duplicated by its menu, saved by Ctrl+S, choice clicked in the drop-down, output picture looked at).

## U1 (behaviour, medium). Settings > Groups and Labels: the first click after typing a name does nothing
**ProPresenter.** Groups and labels are added and coloured in its Preferences (learn.renewedvision.com/propresenter/preferences,
search extract). No source on this case.
**OpenPresenter.** The press ends the typing before the click is delivered (`src/app/editorops.cpp:413`), the name is saved, and
every row of the list is built anew (`src/qml/SettingsWindow.qml:78`, `:84`, `:239`, `:243`): the pressed item is gone before the
release.
**Reproduce.** Settings > Groups. Type a new name in the first row, then click once on the third row: its ✕, its ▲, its name field
or its colour square.
**Observed (Groups and Labels alike).** The typed name is saved ("Zed"), and nothing else happens: the third row is not removed, not
moved, its name field does not get the cursor (what is typed next goes nowhere), no colour dialog opens. Controls without typing:
each acts on the first click. "Add" works in both cases.
**Why it matters.** Setting up groups is a series of rename-then-click steps; each one needs a second click, and text typed after
clicking the next name is lost.
**Fix.** Keep the rows when only a value changes (model = count, rows read `cl.items[index]`), as round 42 did for the screen list.
**Test.** One click on ✕ after typing removes that row and keeps the new name.
**Confidence: high** (run, typed and clicked).

## U2 (behaviour, low-medium). The slide view and thumbnail size are forgotten when the program closes
**ProPresenter.** No source found on whether it remembers them.
**OpenPresenter.** `viewMode` and `columns` are plain properties (`src/qml/SlideGrid.qml:12`, `:13`), while continuous playlist,
view options, action icons and text size next to them are stored.
**Reproduce.** Choose Table view and move the thumbnail slider, quit, start again with the same data folder.
**Observed.** First run: `table`, 7 columns. Second run: `grid`, 4 columns. CCLI number, import scaling, labels and continuous
playlist were kept.
**Why it matters.** An operator who works in Table or Easy view must set it again at every service.
**Fix.** Read and write both through `Prefs`, as the other view settings.
**Test.** A second start shows the view and size of the first.
**Confidence: high** (run, two processes of the program; the values were set by `--eval`, not by the buttons).

## Covered without a finding to report
Run:
- First click after typing: Timers (another timer's Start), Messages (another message), Props Editor (another thumbnail), macro
  editor (another action, after the macro's and after an action's name), Looks, Masks, Stage Editor (another layout; another object
  after the Content field), Clear Groups: one click acts in all. Settings Groups and Labels: U1.
- Theme editor: duplicate, new slide and delete by the slide menu, each undone with Ctrl+Z; a theme used by a message and a Look
  followed the slide after save.
- Lyrics import of a text file named like a song in a playlist with an arrangement: without "replace" a second song is made and the
  item keeps its song and arrangement; with "replace" the file is replaced under the item (which slides then show: not checked).
- Restart with the same data folder: see U2.
- Pro 7 fixtures: first word replaced in Quick Edit on every fixture with such text (not v7 Come Thou Fount, not the empty one),
  then a slide label and a hot key set on each, protobuf compared. Only the edited fields, chord ranges, dates and the rewritten RTF
  changed; on Chords With No Words and Rock Of Ages an all-caps range covering the whole box was folded into the box's own
  capitalization. Playlist item order (a playlist made by the program, not a Pro 7 file): only the two items swapped.
- Message Theme drop-down by clicks (Lower Third, Title and Text, Default) on an untouched theme: stored as chosen.
- Reset All Settings with its button: all 122 controls of the settings pages read as before the changes.
- Skip Next clicked on a daily event: the next date moves one day per click.
- Media outputs, picture only, on 1280x720 and 1024x768 outputs: fit, fill, stretch, custom bounds, alignments, rotation 90, 180 and
  270, both flips (15 cases): all as expected.

Not run: media scaling of a video (the offscreen renderer draws no video frames); group colour inside a presentation; a Pro 7
playlist file (there is no fixture); the name dialogs of Media Bin, Audio Bin and library; Slide Actions window (same action list
as the macro editor, which was run); editor inspector and object list.

## Repairs
- F1: a message takes its theme slide from the same document as the list, by the id of the slide; the stored number is the place in
  the file. Test: `messagesTakeAThemeSlide` (every slide after a duplication, and after the theme is read again; by calls).
- U1: the rows of the group and label lists stay when a value changes. Test: `groupRowsKeepTheClick` (groups; labels use the same
  list).
- U2: view and thumbnail size are stored. Checked with two starts of the program: the second opened in Table with the slider where it was left; no automatic test.
