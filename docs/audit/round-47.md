# Audit round 47: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform,
temporary data. Line numbers are those of the untouched files. No functional finding held up; two UI findings.

## U1 (behaviour, medium). Menus built from a list lose their order: "Other…" moves to where "Verse 1" was
**ProPresenter.** No source checked. Measured against the program's own declared order and SPEC (Group: existing groups, then
Other…, `docs/SPEC.md:238`; arrangement strip: New Arrangement, list, Manager, `docs/SPEC.md:169-170`).
**Reproduce (a).** Open Amazing Grace. Right-click a slide > Group > Other…, type `Vamp`, Return. Open Group again.
**Observed.** Before: `Verse 1 … Blank, Other…`. After: `Other…, Verse 1 … Blank, Vamp`. "Other…" (with its separator) is now
in the first row, where Verse 1 was, so the usual click opens the new-group box.
**Reproduce (b).** In the arrangement strip make `Morning`, then `Evening` (arrangement menu > New Arrangement…). Open the menu.
**Observed.** `New Arrangement… | Morning, Evening, Master | Arrangement Manager…`. The code declares Master before the list.
**Also, with a long list.** 40 groups set while the program runs, window 1280x720: the Group menu opens with "Other…" first
and already offset (`originY` 288). Wheel down, one notch at a time: `contentY` 288, 360, 432, 504, 576, and the fifth notch
jumps back to 288, every time; from there notches up do nothing. Grp 40 is visible at 576 and reachable with the arrow keys.
The "Add to" submenu with 60 playlists scrolls to its end and stops there, as it should.
**Cause.** A `Repeater` inside a `Menu` appends the rows it makes later after the fixed items that follow it
(`src/qml/SlideGrid.qml:251-260`, `src/qml/ArrangementStrip.qml:136-142`). `SlideGrid.qml:302` already has a comment about this
for another submenu. The snap-back was seen only with the reordered menu; that it has the same cause is inferred.
**Fix.** Use `Instantiator` with `insertItem`, as the Theme submenu does (`src/qml/SlideGrid.qml:273`).
**Test.** After Other… > new name, the Group menu still ends with Other…; after two new arrangements Master is above them.
**Confidence: high** (run with real clicks; screenshots checked).

## U2 (behaviour, low-medium). "New playlist / timer / message" leaves the keyboard on "+": a name typed then drives the show
**ProPresenter.** No source (a web search found no article on naming a new Audio Bin playlist, timer or message).
**OpenPresenter.** The Media Bin's New Playlist opens a name box; the "+" of Audio, Timers and Messages creates at once with a
default name and focuses no field (`src/qml/AudioBin.qml:12`, `src/qml/TimersPanel.qml:9`, `src/qml/MessagesPanel.qml:22`;
`src/qml/Main.qml`, `showKeys`). The library "+" > New Header does the same (`src/qml/LibraryPanel.qml`, `playlistPlus`).
**Reproduce.** It Is Well, slide 2 live. Show Controls > Audio (or Timers, Messages) > "+". Type `go on to it now`, press Return.
**Observed.** Focus stays on the "+" button. After the typed words the live row is 3 (was 1, counted from 0); Return then
sends the selected slide again (row 1). Same three times for Audio, Timers, Messages. New Header: live row 1 to 3.
**Why it matters.** Same hazard as round 46 F1, in smaller commands: the wall changes while the operator thinks they are naming.
It needs the operator to expect a name box, so the severity is lower.
**Fix.** Open the name box (audio playlist, header) or focus the title field (message, timer).
**Test.** After "+", typed words with spaces leave the live slide where it is.
**Confidence: high** that it happens (run); medium that ProPresenter differs.

## Covered without a finding to report
- Point 1 (run, real clicks and keys): New Header from the menu lands after the selected item (see U2 for typing). An
  arrangement made from the strip; a group added by clicking the palette, a token dragged to the front, one removed by its menu:
  the live slide stayed, Right went on correctly, Undo brought the token back. A file dropped on a slide gave it a `Media: red`
  action (the background itself was not looked at on an output). A message with a timer token from "Add a Token": the preview
  counted down after Show. A second audience screen with a theme chosen in Looks: its windowed output showed the lyrics in the
  lower third, the first screen was unchanged (the theme's box was moved by code, the choice and outputs were run).
- Point 2 (run): one click after renaming an audio playlist, naming an arrangement and renaming a playlist was taken each time.
- Point 3 (run): Media Bin playlist and folder open a name box. Macro and prop open their editor window, where typing did not
  move the show. New Look, new stage layout, new theme, theme popover open and closed: the live slide did not move. Audio,
  timer, message: U2. Bible import (a file dialog) and markers were not run.
- Point 4 (run): see U1. 60-theme popover not run; playlist context menu "Move to" not run.
- Point 5 (run): a playlist item dragged while `next` ran dropped where aimed and the show went on; canvas text typed while
  `next` advanced twice was stored on the edited slide; the live song renamed keeps advancing and stays marked; a live item
  removed from the playlist: the song still advances; the live song deleted from the library: its slide stays on the wall and
  Right/Left do nothing. Deleting a live playlist or group, and dragging a slide or media cue while advancing, were not run.

## Repairs
- U1: `src/qml/MenuRows.qml` puts rows made later above the fixed item that follows them. Used in the Group menus of the slides and
  of Reflow, Label, the arrangement menu, the preview's screen menu and the new-screen menu; the other menus have no fixed item
  after their list. Test: `menusKeepTheirOrder` (the slides' Group menu). The jump of the wheel with 40 groups was not tried again.
- U2: the "+" of Timers and Messages puts the cursor in the name, the one of Audio opens the name box, New Header asks for the
  name first. Test: `plusPutsTheCursorInTheName` (New Header was not run).
