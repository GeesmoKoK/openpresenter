# Audit round 08: OpenPresenter vs ProPresenter

Date: 2026-12-23. Binary: a copy of the program as it was (`r8/openpresenter`), not rebuilt. Fixtures:
`tests/fixtures/pro7/*.pro`, test pictures made with ffmpeg. Runs used `QT_QPA_PLATFORM=offscreen`, `--screenshot`,
`--eval`, and their own root and XDG folders (`r8/run.sh <name> "<js>"`, `ROOTN=<root> CFG=<cfg>`).

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Renaming a presentation breaks every playlist item that uses it | functional | high |
| F2 | Ctrl+W (Close Window) in a tool window quits the whole program | functional | high |
| U1 | A slide whose media file is gone has no warning and no way to relink | UI | high |
| U2 | The sidebar Filter does nothing while a playlist is shown | UI | high |

---

## F1. Renaming a presentation breaks its playlist items

**ProPresenter.** No source needed: lost work. No page was found that says what ProPresenter does on rename.

**OpenPresenter.** `AppController::renamePresentation` (`src/app/appcontroller.cpp:186`) renames the file and updates
only the selected path. The playlist items keep the old file path, and nothing rewrites them. Calendar and macro
actions find a renamed file by uuid (`findPresentation`); playlist items do not.

**Reproduce.** Playlist "Sunday" with Amazing Grace, Holy Holy Holy, It Is Well.
`App.renamePresentation(<Amazing Grace>, 'Amazing Grace (new)')` (the same call as sidebar ▸ Rename).
The item is then `missing: true`, path empty, still under the old name. It stays so after a restart. `m.png` shows the
warning icon and a section without slides. Renaming a library is not affected.

**Why it matters.** Fixing a song title during Sunday preparation, or during the show, removes that song from every
service order that has it. In the show, Next skips it.

**Fix.** On rename, rewrite `document_path` (and the item name, when it was the old file name) in all items of all
playlists and in playlist templates, keeping the item uuid and arrangement. Keep the live item's mark. Also follow a
file renamed by another program if the uuid can be matched. This also touches the "renaming while live" note of round 7.
**Test.** e2e: two playlists use a presentation; rename it; assert both items are not missing, keep their arrangement,
and are still so after reload.

## F2. Ctrl+W in a tool window quits the program

**ProPresenter.** No source needed: the screens go dark without being asked.

**OpenPresenter.** `src/qml/MainMenu.qml:90`: `Action { text: "Close Window"; shortcut: "Ctrl+W"; onTriggered:
Qt.quit() }`. Menu shortcuts also arrive from tool windows (`Main.qml` says so at `onEditCommand`), and this action has
no guard. Ctrl+W is the usual way to close the window in front. Round 5 stopped show keys from tool windows, not this.

**Reproduce.** `l.js`: show Key Mappings, Slide Actions or the workspace import window, send Ctrl+W to it. The log has
`ABOUT TO QUIT` at once and no screenshot is written. Control: the same script with Ctrl+J keeps running
(`ctl.png`). Not tried: Settings, Looks, Stage Editor, Screens (same menu action, expected the same).

**Why it matters.** An operator closes Settings or the Stage Editor in the middle of a service and the whole show ends:
all outputs close.

**Fix.** Close Window closes the window that has the focus. In the main window it should not silently quit while an
output is on: ask first (or leave quitting to Ctrl+Q with the same question). **Test.** e2e: open Settings, send Ctrl+W,
assert the app is running, Settings is closed and the live slide is unchanged.

## U1. Missing media on a slide is invisible

**ProPresenter.** "Warning Signs in ProPresenter"
(https://support.renewedvision.com/hc/en-us/articles/39074753180179-Warning-Signs-in-ProPresenter, opened): a yellow
warning appears on the single slide, hovering tells the cause, and missing media is relinked "by selecting the missing
file's new location".

**OpenPresenter.** `src/qml/SlideTile.qml` has no missing state: the tile shows the normal media icon and a black
picture. The only sign is the dot on Notifications (`src/app/mediacue.cpp:93`), which does not say which slide in the
slide view. "Locate File…" exists only for Media Bin cues (`src/qml/MediaBin.qml:370`). The Media Inspector of a slide's
media says "File not found" but offers no file choice (by code reading).

**Reproduce.** Add `gone.png` as a media action to slide 1 and `ok.png` to slide 2 of Amazing Grace, move `gone.png`,
start again. `h.png`: slide 1 looks like a slide with a black background.

**Why it matters.** After a move to another computer or a cleaned-up folder, the operator learns of a lost background
or video only when the screens show nothing.

**Fix.** A yellow warning on the tile (grid, table, easy) with the file name in its tooltip, when any media or audio
action of the slide does not resolve. "Locate File…" in the slide menu (and on the warning), which rewrites the path.
**Test.** e2e: the steps above; assert the warning on slide 1 only; relink and assert it goes and the path is saved.

## U2. Filter does nothing on a playlist

**ProPresenter.** Not needed: a visible control of this program has no effect.

**OpenPresenter.** The Filter field is shown in both modes (`src/qml/LibraryPanel.qml:409`), but the list is
`root.playlistMode ? App.playlistItems : root.libraryModel` (`:310`), and only `libraryModel` uses the text (`:101`).
The text also stays and filters the library on the next switch.

**Reproduce.** `m.js`: open the playlist, click Filter, type "grace". `m.png`: all three items are still listed.

**Why it matters.** In a long service order the operator types to find an item and nothing happens.

**Fix.** Either filter the playlist rows too (without changing the indexes used by selection, live mark and drag), or
hide the field in playlist mode. **Test.** e2e: type a filter on a playlist, assert the visible rows.

---

## Covered without a finding to report
- **Run in the app:** restart after setup (extra audience screen, live Look and stage layout are kept), renaming a
  library that a playlist uses, playlist with continuous view.
- **Read in code only:** library and playlist sidebar menus and drag and drop, Capture window and engine (preset,
  quit while recording), audio bin, saving of editor changes on quit, Bible save to playlist, menu bar.
- **Not covered:** theme creation and apply in the running app, stage layout editing, capture run, real displays, a real
  desktop's handling of shortcuts between windows (offscreen reports both windows as active), very long lists beyond
  code reading.

## Side notes (not counted)
- After a restart no playlist and no presentation is selected: the sidebar shows the library (`b.js`), and the current
  audio playlist is the first one again. No source was found for what ProPresenter restores.
- Delete or Backspace never removes the selected playlist item. After a click on the already selected item, Delete
  still acts on the slide selected in the slide view (code reading, undo works).
- One presentation at a time can be selected in the library and added to a playlist. No source for multi-selection.
- No presentation-wide "Go to Next" time; it is set on selected slides, the loop on the last one. The vendor manual
  found by search describes a clock button for it in version 6; version 7 not confirmed.
- A missing playlist presentation has no "Locate" either; remove and add again loses its arrangement.

## Repairs
All four are repaired, with tests in test_e2e.
- F1: `renamePresentation` takes along the items of every playlist and playlist template, what is open and what is on air (`DocStore::renamed`);
  the slide on screen stays and no transition plays. This closes the note of round 7 about renaming a live presentation. A file that another
  program renames is still not followed.
- F2: Close Window closes the tool window that has the keyboard (`KeyMap::closeFocused`). On an output window it does nothing; on the main window it
  still ends the program, like its close button.
- U1: warning with the file name on the tile and the table row, and "Locate File…" in the slide menu; it repairs every slide of the presentation that
  uses the same file. Pictures inside slide objects are not marked.
- U2: the filter hides the other items of the playlist.
