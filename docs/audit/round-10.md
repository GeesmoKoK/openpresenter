# Audit round 10: OpenPresenter vs ProPresenter

Date: 2026-12-23. Binary: a copy of the program as it was (`r10/openpresenter`), not rebuilt. Fixtures:
`tests/fixtures/pro7/*.pro`, small PNG pictures made with a script. Runs used `QT_QPA_PLATFORM=offscreen`,
`--screenshot`, `--eval` (with a QtTest `TestCase` for mouse and keys) and their own root and XDG folders
(`r10/run.sh <name> "<js>"`, `ROOTN=<root> CFG=<cfg>`). Most steps call the functions that the menus call.

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Applying a theme deletes pictures and shapes from slides made in ProPresenter | functional | high |
| F2 | Playlist export and import: two songs or pictures with the same file name become one | functional | high |
| F3 | Importing a playlist again: the new copy cannot be opened, Delete removes the other one, songs are copied again | functional | high |

No UI difference held up. None is listed.

---

## F1. Applying a theme deletes pictures and shapes

**ProPresenter.** No source needed: lost work, also on the live screen. The vendor article "Guide to Using Themes in
ProPresenter" (opened, support.renewedvision.com article 34551484745875) does not say what happens to a slide's other
objects.

**OpenPresenter.** `theme::apply`, lambda `keep` (`src/core/themedoc.cpp:148-152`), means to keep the slide's own
objects. But it drops every object that has a `text` field with no words (`!words && takesText(e)`). Files written by
ProPresenter give pictures and shapes such an empty text. (Objects inserted here have none, `clear_text`, so they stay.)
Used by the toolbar Theme popover, the slide menu and Reflow.

**Reproduce.** Open `v7 - Feature Test.pro`, apply a new theme ("Sunday") to the whole presentation
(`Themes.apply(path, -1, theme, 0, false)`, the call of the three menus). Slide 2 loses "Divider Line" and "Background
Image"; slide 4 loses "web content", "image", "shape" and "a box". The file is saved at once (`r10/count.sh`).

**Why it matters.** A logo, a lower-third bar or a background picture goes away, on air too. The popover's apply can be
undone only while the program runs.

**Fix.** Drop only a box that is nothing but text: empty, and no enabled fill, stroke or media, and a plain rectangle.
Objects that an earlier theme placed still go. **Test.** Apply a theme to the Feature Test fixture; assert the pictures
and shapes are still there; apply a second theme and assert the same.

## F2. Playlist export and import mixes up files with the same name

**ProPresenter.** No source needed: wrong words on the screen.

**OpenPresenter.** Export gives the second file the entry name "Amazing Grace 2.pro" and puts it in the item's local
path. Import looks the item up with `urlFileName` (`src/app/importers.cpp:74, 1021`), which reads the absolute path
first, that is the old name. So both items get the first song. Playlist pictures are looked up by file name only
(`importers.cpp:1026`): both get the last one.

**Reproduce.** Libraries Default and Youth, each with its own "Amazing Grace.pro" (the second holds It Is Well). One
playlist with both, export, import into an empty root. The item named "It Is Well" points to `Amazing Grace.pro`,
the other song. Two pictures `a/welcome.png` and `b/welcome.png`: both items show `b/welcome.png`.

**Why it matters.** On the church computer the second song of the service is the wrong one, with no warning.

**Fix.** On import, first match the entry that the item's local path names (songs) and the full path (pictures, as
`importers.cpp:1005-1009` already does for media inside songs); use the bare name only when that fails. **Test.** The
two cases above; assert two different paths with the right content.

## F3. Importing a playlist again

**ProPresenter.** For songs that already exist, a church team wiki (opened:
github-wiki-see.page/m/borocitychurch/tech-team/wiki/ProPresenter, not vendor documentation) says there is an option
to skip, add a new version or overwrite. For the two playlists with one identity no source is needed: the operator is
stopped.

**OpenPresenter.** The imported playlists are appended as they are, with the same UUID
(`src/app/importers.cpp:1425-1426`). Everything finds a playlist by UUID, so the first one wins. Every song in the
file is also written again as "name 2.pro" (`importers.cpp:1014`), even when the bytes are identical.

**Reproduce.** Export playlist "Sunday" (3 items), import it into an empty root. Add a song at home, export again,
import. The sidebar has "Sunday" (3) and "Sunday" (4) with the same UUID. Selecting the second shows the 3 old items.
`deletePlaylist` on the second removes the first (the 4-item one stays). Importing one file three times gives
"Amazing Grace.pro", "Amazing Grace 2.pro" and "Amazing Grace 3.pro", byte for byte the same.

**Why it matters.** The new order of service from the band leader cannot be opened, and deleting the "old" one hits the
other. The library fills with copies.

**Fix.** Give an imported playlist (and its folders) a new UUID when that one is in use, or replace after asking. Reuse
a song that is identical (`sameContent`, as the ProPresenter 6 import does for media); for a changed one ask: replace,
keep both, skip. A `.proplaylist` without a zip (`AppController::importPlaylistFile`, `appcontroller.cpp:548`) appends
the same way, by code reading. **Test.** Import two versions; assert each opens its own items, and one `.pro` per
identical song.

---

## Covered without a finding to report
- **(a)** Theme apply: see F1. A changed theme applied a second time was followed in code only (placed objects are
  taken away again, words kept); not run.
- **(b)** Run with mouse and keys: frame selection, drag of two objects, arrow nudge, Ctrl+C / Ctrl+V to another slide,
  Ctrl+Z, Ctrl+A, Ctrl+D, Delete. Align and arrange: code only. Resize handles exist for one object only; no source was
  found for resizing several in ProPresenter.
- **(c)** Run: a calendar event that really fires (2 s ahead) starts a macro that shows a message, over a live slide
  and the demo timers; then the Clear All clear group (slide and messages cleared). Props in this mix and a timer
  token changing: not checked.
- **(d)** Live stage layout: position, size and background changed while a windowed stage screen was open; the picture
  follows (`st1.png`).
- **(e)** `kill -9` of the program's own process some seconds after adding a playlist, a message and two objects: all
  were kept. Saves are atomic (`QSaveFile`). Kill in the middle of a write and unsaved typed text: not tried.
- **(f)** Bundle, text and playlist imported into empty roots: songs and the picture arrive. Text export keeps group
  names.
- **(h)** Main window 1280x720 and 2560x1440, long song, playlist, timer and message names, white and pale yellow slide
  labels (dark text is used), editor and the Timers and Messages panels at 1280x720. Empty states of the slide view:
  nothing to compare.

## Side notes (not counted)
- A delayed action still runs after Clear All: a macro with a message delayed 3 s, triggered, then Clear All; the
  message appears 3 s later (`dl.js`, `actions.cpp:522`, nothing cancels the timer). Slide actions use the same code.
  No source was found for what ProPresenter does, so it is not counted; worth a look on a real install.
- A long timer name is shown from its end in the narrow name field ("ery long timer name here", `s-timers.png`).
- Align "distribute" also moves locked objects (`editorops.cpp`, `align`, `distH`/`distV`; code reading).
- `learn.renewedvision.com` did not resolve.

## Repairs
All three are repaired, with tests in test_core and test_library.
- F1: a theme only takes away boxes that show nothing without words (no fill, no line, a plain rectangle), a filled box without words that has the name of
  one of the theme's text boxes, and what an earlier theme placed. The words go to the theme's text box, not to a filled shape before it.
- F2: a song is found by the entry that its item names, a picture by its whole path; the bare name counts only when that fails.
- F3: a playlist that was imported before gets its own ids. A song that the library has already, unchanged, is used and not copied. A changed one is added
  with a number, or replaces the old one if Settings ▸ Import says so. A picture that differs from the one written before no longer overwrites it; the same
  holds for bundles. There is no question for each song.
