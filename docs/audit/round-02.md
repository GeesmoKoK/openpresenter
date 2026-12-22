# Audit round 02: OpenPresenter vs ProPresenter

Date: 2026-12-22. Binary: `build/openpresenter` as it was, not rebuilt. Fixtures: `tests/fixtures/pro7/*.pro`.
Screenshots, logs and the runner are in `/tmp/claude-1000/s/368714180874/scratchpad/audit2/` (called `audit2/` below).
Every run used `--screenshot` with its own root, `XDG_CONFIG_HOME` and `XDG_DATA_HOME`. Keys and clicks were sent from
`--eval` with a QtTest `TestCase`:

```
run.sh <name> "<js>" [--open <file> --mode <mode> ...]     # writes <name>.png
const t = Qt.createQmlObject('import QtTest; TestCase { when: false; name: "a" }', win);
const g = t.findChild(win, 'slideGrid');  t.mouseClick(g.itemAtIndex(2), 60, 60, Qt.LeftButton, Qt.ControlModifier)
```

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Several slides cannot be selected in Show mode; Ctrl/Shift+click sends the slide live | functional | high |
| F2 | No Quick Edit: fixing a typo means leaving Show mode | functional | high |
| F3 | Slide number + Enter does not jump to that slide | functional | medium-high |
| U1 | The slide view shows one playlist item; ProPresenter shows the whole playlist (Continuous Playlist, on by default) | UI | high |
| U2 | Playlist headers have no header settings: no gear, no colour, no timer, no Trigger | UI | high |
| U3 | Reflow is one flat text with typed `[Group]` lines, without per-slide blocks and their arrow menu | UI | medium |

---

## F1. Several slides cannot be selected in Show mode; Ctrl/Shift+click sends the slide live

**ProPresenter.**
- "Guide to Using Themes in ProPresenter" (https://support.renewedvision.com/hc/en-us/articles/34551484745875):
  "Select the slides you want to update, right click, hover on theme", then the theme is applied to all of them.
- "Understanding the ProPresenter User Interface" (https://support.renewedvision.com/hc/en-us/articles/360041345954):
  the Text button formats the selected slides, in the plural.
- The shortcut table (https://support.renewedvision.com/hc/en-us/articles/360042123293) has Edit ▸ Select All
  (Cmd/Ctrl+A).
- The official pages found do not name the mouse modifiers. A user's notes on ProPresenter 7, not an official source,
  do: Shift+click for a range, Ctrl+click for separate slides, in Show mode
  (https://blog.angang.ca/posts/2021/notes---propresenter-7/).

**OpenPresenter.** The selection is one integer, `selectedRow` (`src/qml/SlideGrid.qml:13`). The click handlers never
read the modifiers and always trigger: grid at `SlideGrid.qml:189-192`, table at `SlideGrid.qml:274-277`. Log of
`multi.log` (Amazing Grace, 7 slides):

```
click 0: liveRow 0 sel 0
ctrl+click 2: liveRow 2 sel 2
shift+click 4: liveRow 4 sel 4
ctrl+A: sel 4   (only tile 4 is selected)
```

So an operator who tries to select slides during a service puts them on the screens. `multi.png` shows slide 5 live
after the Shift+click. Ctrl+A does nothing because `SlideGrid.command()` (`SlideGrid.qml:43-54`) has no `selectAll`.
Click slide 2, Ctrl+click slide 4, Delete: the count goes from 7 to 6 (`multidel.log`). Group, Label, Theme, Copy and
Delete work on one slide only, so marking a four-slide chorus takes four rounds of the menu.
The toolbar Text popover (`src/qml/TextPopover.qml`, `apply()`) can pass only one slide or the whole presentation.

**Expected fix.**
- Keep a list of selected rows. Ctrl+click toggles one, Shift+click selects a range from the last one, Ctrl+A selects
  all, Ctrl+Shift+D clears. None of these triggers a slide. A plain click still triggers and selects only that slide.
- Right-click on a selected slide keeps the selection; on another slide it selects that one.
- Cut, Copy, Paste, Duplicate, Delete, Group, Label, Theme, Enable/Disable and the Text popover act on the whole
  selection, with one undo step.
- Do it in Grid, Table and Easy. Files: `src/qml/SlideGrid.qml`, `src/qml/TextPopover.qml`, `src/qml/TopToolbar.qml`,
  `src/app/slideops.cpp` (the calls take one cue; deleting several must allow for shifting indexes).

**Confidence: high** for the missing multi-selection, medium for the exact modifiers.

---

## F2. No Quick Edit: fixing a typo means leaving Show mode

**ProPresenter.**
- Official blog, "See a typo? Fix it on the fly" (https://webflow.renewedvision.com/blog/see-a-typo-fix-it-on-the-fly,
  22 April 2026): right-click the slide, choose Quick Edit, and fix it "without accidentally showing the slide on
  screen!"
- The "Volunteer Operator's Guide to ProPresenter 7" (https://renewedvision.com/blog/volunteer-operators-guide-to-propresenter-7)
  says the same, and that closing the editor saves the change.
- The product page (https://www.renewedvision.com/propresenter/media-and-slides) also lists it.
- The ProPresenter 6 manual, seen only through search, describes a small floating window that stays open while you
  keep clicking slides. This was not confirmed for version 7.

**OpenPresenter.** The slide menu, dumped from the running app (`slidemenu.log`, `quickedit.png`), is: Edit Slide, Cut,
Copy, Paste, Duplicate, Delete, Group, Label, Theme, Hot Key…, Actions & Go to Next Timer…, Transition…, Media
Inspector…, Enable / Disable Slide, Copy Text (`src/qml/SlideGrid.qml:314` onwards). "Edit Slide" (`:317`) and
double-click switch the main window to Edit mode (`src/qml/Main.qml`, `onEditSlide`), which hides the slide grid, the
library, the preview, the clear buttons and the Show Controls (`editslide.png`). Searching `src/` for "quick edit" and
"quickEdit" finds nothing. SPEC §1.5 (line 218-219) lists Quick Edit; GAPS.md does not mention it as missing.

**Expected fix.** Add "Quick Edit…" to the slide menu, next to Edit Slide. It opens a small floating, non-modal window
with the slide and its text editable in place. Closing it saves, as one undo step. Opening it must not trigger the
slide. If the slide is live, the outputs update when it is saved. The keys typed there must not reach the show-mode
shortcuts. Reuse `EditorCanvas.qml` or the RTF text code, so the formatting survives. Files: `src/qml/SlideGrid.qml`,
a new `src/qml/QuickEditWindow.qml`, `src/app/editorops.cpp`.

**Confidence: high.** Two official posts describe it, and the menu was dumped from the app.

---

## F3. Slide number + Enter does not jump to that slide

**ProPresenter.** "Volunteer Operator's Guide to ProPresenter 7"
(https://www.renewedvision.com/blog/volunteer-operators-guide-to-propresenter-7): "hit 10 and enter, and it will jump to
that blank slide". The guide presents it with the letter keys for groups. The official shortcut table does not list it.

**OpenPresenter.** Digits are only looked up as hot keys (`KeyMap::handle`, `src/app/keymap.cpp:222` onwards), and Enter
triggers the selected slide (`src/qml/Main.qml:154`, `SlideGrid.triggerSelected()`, `SlideGrid.qml:75`). Log of
`number.log` (slide 2 live, no hot keys assigned):

```
live 1  |  after 5: 1  |  after Enter: 1  sel 1  |  control: Right -> 2
```

Typing 5 and Enter fires slide 2 again, with its actions, instead of going to slide 5. Control (`digitctl.log`): with
"5" set as the hot key of slide 5, the same key press goes to it, so the digits do reach the app.
Screenshot: `number.png`. SPEC §5.1 does not mention this shortcut.

**Expected fix.** In Show mode with focus outside text fields, digits collect into a number, and Enter (main or keypad)
triggers that slide number of the selected presentation, in the order of the active arrangement. Esc, any other key or
about 2 s without a key drops the number. An out-of-range number does nothing: it must not fall back to the selected
slide. Show the number typed, for example in the slide view footer. A digit assigned as a hot key keeps working as a hot
key: ProPresenter's rule for that conflict was not found. Files: `src/app/keymap.cpp`, `src/qml/Main.qml`,
`src/qml/SlideGrid.qml`, SPEC §5.1.

**Confidence: medium-high.** The source is official but a video transcript, like F1 of round 1.

---

## U1. The slide view shows one playlist item; ProPresenter shows the whole playlist

**ProPresenter.**
- KB "Viewing My Full Playlist" (https://support.renewedvision.com/hc/en-us/articles/360041348254): with **View ▸
  Continuous Playlist** every element of the playlist is in the slide view at once. "This option is enabled by default."
- "ProPresenter 7 Interface Overview 2022" (https://www.renewedvision.com/blog/propresenter-7-interface-overview-2022):
  select a presentation in a playlist, keep scrolling, and you see the slides of all the others.

**OpenPresenter.** `SlideGrid` has one `path` (`src/qml/SlideGrid.qml:10`) and one `SlidesModel`. With a playlist of
Worship (header), Amazing Grace, It Is Well, Sermon (header) and Come Thou Fount, the slide view has the 7 tiles of
Amazing Grace and an empty area under them (`playlist.png`, `playlist.log`). Nothing shows what comes next, and a click
in the sidebar is needed to reach any other item. The View menu, dumped in `playlist.log`, has no Continuous Playlist.
Searching `src/` for "continuous" and "contiguous" finds nothing. SPEC §4.24 describes the behaviour; GAPS.md does not
list it.

**Expected fix.**
- Add View ▸ Continuous Playlist, checkable, on by default, saved, and available to Key Mappings.
- When it is on and a playlist is selected, the slide view is one scrolling list with a section per item: its title bar
  (with the item's own destination, transition, arrangement and timeline buttons) and its slides under it. Headers are
  drawn as bars (see U2); media items and placeholders get a row.
- Selecting an item in the sidebar, or Up/Down, scrolls to it. Next past the last slide scrolls to the next item.
- Grid, Table and Easy all do it. The item's arrangement applies to its section only, and the same presentation twice in
  a playlist must mark only the live one.
- Load the sections lazily, so a long playlist stays quick.
- When it is off, or a library is selected, keep the present view. Files: `src/qml/SlideGrid.qml` (move header + slides
  into a section component), `src/qml/MainMenu.qml`, `src/qml/LibraryPanel.qml`, `src/app/appcontroller.cpp`.

**Confidence: high.** A whole KB article is about it, and it is the default. It is the largest change of the six.

---

## U2. Playlist headers have no header settings: no gear, no colour, no timer, no Trigger

**ProPresenter.** KB "How to Create a Countdown for an Audience Screen"
(https://support.renewedvision.com/hc/en-us/articles/360050786794): a header can be given a colour. The gear icon in the
Show area opens the header settings, where it is also renamed. There, one drop-down picks a timer and another Start, Stop
or Reset. A Set Configuration box changes the timer's settings, and a **Trigger** button runs it.

**OpenPresenter.**
- "+ ▸ New Header" always makes a header called "Header" in #5164E1 (`src/qml/LibraryPanel.qml:423`).
- Selecting a header leaves the previous presentation in the slide view (`header.png`, header selected;
  `playlist.log`: `header selected -> tiles 7`), so there is nowhere to see or change it.
- In its right-click menu, dumped in `headermenu.log`, only "Remove from Playlist" is enabled. Rename is disabled
  (`LibraryPanel.qml:491`).
- By code reading: the only edit is a double-click rename (`LibraryPanel.qml:350`), which removes the header and adds a
  new one, so any actions stored in a ProPresenter header are lost.
- No code reads or writes the `actions` of `Header` (`proto/playlist.proto:93-96`). `src/app/appcontroller.cpp:268` and
  `:397` handle only the colour.

**Expected fix.** Selecting a header shows a bar in the slide view, filled with the header colour, with its name, a gear
and, when it has an action, a Trigger button. The gear opens a popover: name, colour, timer, Start/Stop/Reset, Set
Configuration. Store it in `Header.color` and `Header.actions`, and run it with `Actions::runList`. Rename in place, so
the uuid and the actions are kept. Enable Rename and add Color in the right-click menu. Files: `src/qml/SlideGrid.qml`,
`src/qml/LibraryPanel.qml`, `src/app/appcontroller.cpp`; reuse the timer row of `src/qml/ActionListEditor.qml`.

**Confidence: high.** The KB describes the gear, the colour and the Trigger button. The exact look of the bar is not
described in its text. This has a functional side too, and is counted once, as UI.

---

## U3. Reflow is one flat text with typed `[Group]` lines, without per-slide blocks

**ProPresenter.** KB "How to Use Reflow Editor in ProPresenter"
(https://support.renewedvision.com/hc/en-us/articles/34513457866899): transitions and themes are reached by clicking
the arrows on each slide, so each slide is its own block. Insert Slide Break splits at the cursor, and Delete at the start
of a slide merges it with the one before. The ProPresenter 5 and 6 manuals, seen only through search, describe the arrow
at the right end of the divider between slides, with the group label and colour (5) or the slide's full right-click
menu (6). SPEC §3.3 also asks for a block per slide with an arrow for group, transition and theme.

**OpenPresenter.** `src/qml/ReflowView.qml:48` is a single `TextArea` for the whole presentation. `reflow.png`: slides
are separated only by a blank line, and the groups are literal text such as `[Verse 1]` that the user types and can
break. There are no dividers, no slide numbers and no group colours in the text. No control in the text area belongs to
a slide: to set a slide's group, theme or transition you go back to Show mode. The format is private syntax: `---` is
an empty slide (`src/app/importers.cpp:312-330`).

**Expected fix.** Draw one block per slide: a divider with the slide number, the group name on its colour, and an arrow at
the right that opens the slide's menu (Group, Label, Theme, Transition), then the text of that slide. Alt+Return and the
button split the block at the cursor, Backspace at the start merges it with the previous one, and Up/Down cross between
blocks. The brackets and `---` are no longer shown, and a blank line inside a slide stays a blank line. Keep the
thumbnails at the right with the size slider. Files: `src/qml/ReflowView.qml`; split and merge in `src/app/slideops.cpp`.
The text form can stay for plain-text import.

**Confidence: medium.** The current KB confirms the arrows on each slide. The dividers and the group menu come from older
manuals, and no version 7 screenshot could be checked.

---

## Covered without a finding to report
- **Run in the app, one state each:** Edit mode with nothing selected, Looks window, Screens configuration (Hardware
  tab), Messages and Timers panels, stage layouts in Show Controls, media bin while empty. Timers match the KB article on
  every control it names: type icon, collapse arrow, reset, time, Start/Stop, Overrun, AM/PM. Looks match its KB article:
  layer rows, a column per screen, theme per Presentation row, Enable Identify, Make Live (labelled "Live").
- **Read in the code only:** arrangement strip and manager, Bible, media bin menus and drag and drop, Quick Search, menu
  shortcuts, library and playlist menus. The menu shortcuts match the official table for the entries compared.
- **Not covered:** props and macros editors, stage editor, clear groups window, preferences, import/export round trips,
  media inspector, inspector tabs with an object selected, calendar.

## Side notes (not counted)
- The Arrangement submenu is disabled for a presentation in a library (`LibraryPanel.qml`, `itemMenu`). The KB "Using
  Groups and Arrangements" (https://support.renewedvision.com/hc/en-us/articles/360041809973) says it works in the
  Library or a Playlist. By code reading.
- Slides cannot be dragged to a new position in the slide view: `SlideTile.qml` has no drag. ProPresenter very probably
  allows it, but no official text was found, so it is not a finding.
- `learn.renewedvision.com` and `files.renewedvision.com` (the version 7 user guide PDF) did not resolve from here.
