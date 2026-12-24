# Audit round 55: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions `r55*` in a copy of `tests/test_e2e.cpp`, offscreen platform,
temporary data, Linux, Qt 6.10.3. Where clicks or keys are named they were synthesized; the rest was done by calling functions.
The PowerPoint deck was made by a script (title and body placeholders, a master with `txStyles`, two layouts, table, picture,
Hebrew and Arabic text, one theme-colour background). Line numbers are those of the untouched `src/` files. Three functional
faults and one UI difference.

## F1 (functional, high). PowerPoint: placeholders ignore the size, colour, alignment and anchor of the layout and master
**ProPresenter.** Importing as an editable presentation keeps text and objects (Renewed Vision,
[Importing PowerPoint files natively](https://support.renewedvision.com/hc/en-us/articles/45377042213011-Importing-PowerPoint-files-Natively-within-ProPresenter),
search extract only; older articles say not all formatting converts).
**Reproduce** (`LibraryOps.importFiles`). Slides whose runs carry no `sz` or colour, as PowerPoint writes unchanged placeholders.
**Observed** (2 slide units per point).

| Text | Deck says | Imported |
|---|---|---|
| Title (master `titleStyle`) | 66 pt, yellow, left | 44 pt, white, centred |
| Title slide title (layout `lstStyle`) | 80 pt, red, bottom | 44 pt, white, middle |
| Subtitle (layout) | 36 pt, centred | 28 pt, left |
| Body level 1 / 2 (master `bodyStyle`) | 40 / 20 pt, cyan, top | 28 / 28 pt, white, middle |

**Cause.** `src/app/importers.cpp:867-870` takes only the box (and a `pPr` alignment) from the layout or master shape; `lstStyle`,
`txStyles` and `bodyPr anchor` are not read. `:939` uses fixed 44/28/18 pt and `:947` centres every title without its own `algn`.
**Fix.** Resolve size, bold, colour, alignment and anchor per level: slide, layout, master shape, master `txStyles`.
**Test.** A deck with the values above: the text boxes have them.
**Confidence: high.**

## F2 (functional, medium). Quick Search: Return right after typing opens the result of the previous query
**ProPresenter.** No source; any search is expected to open what matches the words in the field.
**Reproduce** (real keys). Quick Search, type `holy`, wait; Ctrl+A, type `zebra` (a song "Zebra Song" exists), press Return at once.
**Observed.** "Holy Holy Holy" opens and the search closes. With a 400 ms pause before Return, "Zebra Song" opens. With 315 songs,
`morning` then `river number 299` + Return opened "Holy Holy Holy" too. Ctrl+Return (add to playlist) goes the same way (read).
**Cause.** `src/qml/SearchWindow.qml:23` searches 150 ms after the last key; `openCurrent` (`:25`) uses `results` as it is.
**Fix.** In `openCurrent`, if `debounce.running`: stop it and search first.
**Test.** The steps above open "Zebra Song".
**Confidence: high.**

## F3 (functional, medium). PowerPoint import drops bullets and list levels
**ProPresenter.** Text lists are part of the text that an editable import keeps (same article as F1; it does not name bullets:
no direct source).
**Reproduce.** Body placeholder with `buChar` in the master; three paragraphs at level 0 and one at level 1.
**Observed.** Four plain lines, no bullet, no indent: the sub-point looks like a fourth point.
**Cause.** `src/app/importers.cpp`, `readSheet` (`:634`): of `pPr` only `algn` is read; no `lvl`, `buChar`, `buAutoNum`, `buNone`.
**Fix.** Make a text list per level (the program already draws bullets and numbering).
**Test.** The file above: three bulleted paragraphs and one indented.
**Confidence: high** that they are lost, medium on what ProPresenter shows.

## U1 (UI, medium). PowerPoint backgrounds given as theme colours import black
**ProPresenter.** See F1; no source that names backgrounds.
**Reproduce.** A slide with `<p:bg>` solid fill `schemeClr dk2` (dark blue in the theme).
**Observed.** No background colour: the slide is black.
**Cause.** `src/app/importers.cpp:698` keeps a background only if the element is `srgbClr`, although `readColor` resolves theme colours.
**Fix.** Keep theme colours too; do it with F1, so that the text colour fits a light background.
**Test.** The slide above has background `#1F3A7A`.
**Confidence: high.**

## Covered without a finding to report
Run:
- Point 1: Reflow by keys on the song on air (typing, delete all, Return, multi-line paste, undo, Alt+Return on the live slide,
  Backspace joining the live slide into the one before and undo) and on a song not on air; Quick Edit typing, paste, Ctrl+Z,
  Backspace, Escape, and left open while another song was triggered: all saved where expected (one harmless `TypeError` in the log
  from `QuickEditWindow.qml:67` on close). Leaving Reflow by the toolbar or Ctrl+S: arrows run the show. Messages (click, double
  click, tokens added while on air, Show), a timer (start, duration changed while running: 00:09:58 and still running, stop),
  props by click and double click, the stage message field.
- Point 2: plain text (5 slides, groups including "Coro:"), a title slide, table (one text box, a line per row), picture, Hebrew
  and Arabic (drawn from the right); playlist file and bundle exported and imported again, the announcement destination kept.
- Point 3: a stage layout with 23 kinds of text object resolved with a song on air, with an announcement from the playlist beside
  it, after Next, and with the slide layer cleared: the objects follow the main layer. No media, so video and audio countdowns and
  markers stayed empty; the objects without text (slides, colours, screen preview, chord chart) were not checked.
- Point 4: 300 more songs (refresh 80 ms), search while live (the output does not change; results stop at 100 without saying so),
  rename of the song on air to an existing name ("Holy Holy Holy 2"), live file rewritten and removed by another program, a new
  library. Delete of the live song keeps its words on screen; Ctrl+Z does not bring the file back (it is in the trash; no source
  that ProPresenter undoes this).
- Point 5: Screens, Looks, Settings, Stage Editor, Capture, Masks, Test Patterns, a transition window, Calendar, Clear Groups, Props
  Editor, macro editor opened once; Tab moves through Calendar, Clear Groups, Props Editor and macro editor. Escape closes Settings
  and Quick Edit but none of the other windows listed (no source that ProPresenter closes them with Escape). With the interface at
  125 % on a 1280x720 screen (1024x576 usable), the main window's minimum stays 1280x720 (`src/qml/Main.qml:10`, as `SPEC.md`
  asks), and at 150 % on 1920x1080 it needs the whole screen, without room for title bar or task bar. Offscreen has no window
  manager, so clipping was not seen.

## Not run
Point 3: saving the playlist and reading it again in a new start of the program (only export and import). Point 4: sorting by
column, folders of playlists. Point 5: tab order of the other windows, Return on each dialog, the action palette, dialogs inside
the main window, a visual check for clipped labels in every window.

## Repairs
- **F1, F3, U1.** `importers.cpp`: every level of the slide's shape, its layout, its master and the master's `titleStyle`/`bodyStyle` is
  read (`Level`, `readLevels`) and fills in what the one before does not say: size, bold, italic, colour, alignment, bullet and indent.
  The anchor is read in the same order. Without one the text stands at the top, as in PowerPoint (it was in the middle). Bullets and
  numbering become list marks of the paragraph. Theme colours count as backgrounds. Test `pptxPlaceholdersFollowTheirMaster`.
  Not read: spacing before and after paragraphs, `defaultTextStyle`, picture bullets (shown as dots). Not tried with a real deck.
- **F2.** `SearchWindow.qml`: `openCurrent` searches first if the words changed. Test `quickSearchReturnFollowsTheWords`, which fails
  without the repair.
