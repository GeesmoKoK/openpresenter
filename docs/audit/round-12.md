# Audit round 12: OpenPresenter vs ProPresenter

Date: 2026-12-23. Binary: a copy of the program as it was (`r12/openpresenter`), not rebuilt. Runs used
`QT_QPA_PLATFORM=offscreen`, `--eval`, their own root and XDG folders (`r12/run.sh`, `ROOTN=<root> CFG=<cfg>`), volume 0.
Test text files and videos were made with printf, iconv and ffmpeg.

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Text import: a line "Verse 1" or "Chorus" without brackets is not a group; it is shown on screen as a lyric | functional | OpenPresenter high, ProPresenter medium |
| F2 | Text import: a file that is not UTF-8 (Windows ANSI, UTF-16) is imported with broken letters and no warning | functional | high |
| U1 | Settings at its smallest size (720x480) cuts off buttons and text | UI (small) | high |

---

## F1. Group names on their own line are imported as lyrics

**ProPresenter.** Search extracts only; the pages themselves ask for sign-in or were too large. Vendor article "How do I
import plain text files into ProPresenter?" (support.renewedvision.com article 360011789393): a line that holds only one
of a list of section names starts a new group with that name. The article on group labels (360011515094) says labels can
be assigned from a text file that is prepared. Both extracts point at version 6 or do not name a version; the exact list
of names was not seen.

**OpenPresenter.** The importer knows only `[Name]` as a group line (`src/app/importers.cpp:298`, `parseBlocks`). Every
other line is slide text (`:307-312`). A `.txt` goes there at `:1444`.

**Reproduce.** `txt.js`: a CRLF file with `Verse 1`, two lines, blank, `Chorus`, one line, blank, `Verse 2`, one line.
Result: three slides, no groups, and the live slide reads "Verse 1 / Amazing grace how sweet the sound / ..." on the
output and on the stage (`sh.png`, left).

**Why it matters.** The congregation reads "Verse 1" and "Chorus". The song also has no groups, so no arrangement, group
colours or group hot keys until every slide is fixed by hand.

**Fix.** On file import only, take a line that is exactly a global group name, or Verse, Chorus, Bridge, Pre-Chorus, Tag,
Intro, Outro, Ending with an optional number and colon, as a group line. A longer line stays text ("Chorus of angels").
**Test.** The file above: three slides in groups Verse 1, Chorus, Verse 2, and no slide text holds those words.

## F2. Text files that are not UTF-8 are damaged

**ProPresenter.** No source needed: wrong words on screen.

**OpenPresenter.** `src/app/importers.cpp:1444` reads every text file with `QString::fromUtf8`.

**Reproduce.** `txt.js`: a Windows-1252 file with "Señor" and "salvó" shows "Se�or" and "salv�" on the slide, the
preview and the stage (`sh.png`, right). A UTF-16 file (Notepad "Unicode") becomes unreadable: a space between all
letters, the `[Verse 1]` line not found (`txt/out_u16.txt`). UTF-8 with a BOM is fine.

**Why it matters.** Old song folders with accents are imported in one go; the damage is found during the service.

**Fix.** Use the BOM to pick UTF-16; else UTF-8, and if the bytes are not valid UTF-8, read them as Windows-1252 (or
Latin-1). **Test.** The same words in the three encodings give the same slide text.

## U1. Settings at its minimum size cuts controls

**ProPresenter.** No source needed: cut-off controls.

**OpenPresenter.** `src/qml/SettingsWindow.qml:14` allows 720x480; the pages take the width of the view (`:63-65`) but
some rows are wider. At that size: "Choose…" of the workspace folder and of the sync folder shows about its first two
letters, "Set" (network password) is half cut, and the update note on General runs out of the window.

**Reproduce.** `win.sh w_set "Settings" "settingsWindow.tab=N; settingsWindow.width=720; settingsWindow.height=480;
settingsWindow.show()"` for N 0, 3, 5, 6 (`w_set.png`, `sets.png`). Default size is 860x600, so only a shrunk window.

**Fix.** Let the path labels and the fields shrink and the note wrap, or raise the minimum width. **Test.** At 720x480
every button of every page lies inside the window.

---

## Covered without a finding to report
- **(a)** Code only: documents, show-control files, themes, screens, stage, Bibles, bundles and copied media are all
  written atomically (`QSaveFile`); editor and Reflow changes are saved 0.4 s after the change. No kill run.
- **(b)** Run with short videos: a slide video (Stop) starts again when its slide is clicked again; "Go to Next" after
  media advances when the video ends. Code only: loop count, loop time, soft loop, in/out, end behaviours, retrigger
  setting, audio playlist next / random / repeat.
- **(c)** Code and the Clear Groups window at its size with a long group name. No clear run.
- **(d)** Stage message field and stage thumbnails with a live slide. Several stage screens, chords, notes: not run.
- **(e)** Code only (align, distribute, arrange, remove, paste, duplicate). The editor has no Group of objects; no source
  found or looked for that ProPresenter has one.
- **(f)** Run: text import with CRLF, BOM, Windows-1252, UTF-16 (F1, F2). ProPresenter 6, PowerPoint, bundle: not run.
- **(g)** Run: the longest verse plus one more on one slide; the text shrinks to fit. Several translations: not run.
- **(h)** Code only (Quick Edit window).
- **(i)** Seen: Clear Groups, Calendar (empty), Settings (all pages, U1), Looks and Screens (one screen), Stage Editor.
  Media Inspector, Theme editor, Calendar event editor: not seen.

## Side notes (not counted)
- Text typed on the editor canvas is stored when the typing ends (code reading, `editorops.cpp`); a crash loses it. No
  source for what ProPresenter does.
- Stage Message: the field is not filled from the message that is showing; with a message up, the button reads "Hide",
  so typing a new text and clicking it removes the message instead of replacing it (Enter replaces it). Code reading,
  `StageControls.qml:48-49`.
- On the last slide of a playlist item the "next slide" of the stage is empty, although Next goes on to the next item
  (`AppController::nextText`, code reading). Not checked against ProPresenter.

## Repairs
All three are repaired, with tests in test_library.
- F1: in a text file without "[ ]" lines, a line that is only a usual section name (with a number or a colon, English or Spanish) or one of the user's groups
  starts a group. A section that comes again with the same words is there once, and the song gets an arrangement with its order. The same section name with
  other words gets a number.
- F2: UTF-16 with its mark, UTF-8 and Windows-1252 are told apart; the same for Bibles in USFM.
- U1: the window can no longer be made smaller than its content (860 wide, its normal size).
- Side note, Stage Message: with another text typed, the button reads Show and replaces the message.

## Found by the macOS run of v0.2.2
Pictures of playlists with the same file name, in a folder reached through a link, were mixed up after export and import: the file in the
package had the path behind the link, the playlist the path of the link. The package now uses the path of the playlist. Test: `playlistWithTheSameNamesAndTwice`.
