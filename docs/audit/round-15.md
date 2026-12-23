# Audit round 15: OpenPresenter vs ProPresenter

Runs: copy of the program, offscreen, fresh demo workspace, JavaScript through `--eval`.
The UI functions behind the menus and buttons were called; no clicks or keys were sent. Areas: song import, arrangements and undo, timers, search.

## F1 (functional). A SongSelect-style text file puts the copyright footer on screen as lyric slides, and no CCLI data is filled
**ProPresenter.** SongSelect songs arrive with the copyright fields already filled in
(https://support.renewedvision.com/hc/en-us/articles/360041815033-Importing-from-SongSelect; that the information is pre-filled, and that a
downloaded file can be imported by hand, come from search extracts). No source seen on its exact parsing of a .txt file.
**OpenPresenter.** `imp::fromSongText` (`src/app/importers.cpp:427`) treats every paragraph as lyrics; nothing reads the title line or the
`CCLI Song #` footer.
**Reproduce.** Import (`LibraryOps.importFiles`) a text file: title `Amazing Test`, `Verse 1` + 2 lines, `Chorus` + 1 line, then the footer
(`CCLI Song # 4768151`, authors, `(c) 2006 ...`, `For use solely with the SongSelect Terms of Use...`, `CCLI License # ...`).
Result, 4 slides: 1 Verse 1; 2 Chorus; 3 **Chorus**: the whole footer, licence number included; 4 (no group): `Amazing Test`, the title, after
everything else. `SlideOps.ccli` of the new file: author, title, publisher empty, song 0, year 0.
**Why it matters.** Next after the chorus shows the licence text to the congregation, and CCLI reporting has nothing.
**Fix.** When the text has a `CCLI Song #` line: cut from there into `ccli` (number, authors, year, publisher) and take the first line as title.
**Test.** That file: two slides, `ccli.song == 4768151`.
**Confidence: high** (run).

## F2 (functional). Any arrangement change wipes the presentation's undo history, and itself cannot be undone
**ProPresenter.** Undo is Ctrl+Z (https://support.renewedvision.com/hc/en-us/articles/360042123293, search extract). No source says whether
it covers arrangements; the loss of earlier slide undo is a fault by itself.
**OpenPresenter.** Arrangement edits go through `commit()` (`src/app/importers.cpp:1458`: touch and save, no snapshot). `EditorOps` takes that
for a change by another view and drops every undo and redo step of the file (`src/app/editorops.cpp`, "edited by another view").
**Reproduce.** Amazing Grace: delete slide 1 as the grid does (`beginSlideOp`, `deleteSlide`, `endSlideOp`): `canUndo` true. New Arrangement
(`LibraryOps.newArrangement`): `canUndo` **false**; the slide cannot be restored. Second run: arrangement `Sunday AM` = V1/V1/V1, then
`EditorOps.undo(path)`: unchanged. After `deleteArrangement`, undo does not bring it back.
By code: Delete in the Arrangement Manager asks nothing (`src/qml/ArrangementStrip.qml:179`); drag reorder is `setSequence` (`:30`).
**Why it matters.** One drag in the arrangement strip and a slide deleted by mistake before the service is gone for good.
**Fix.** Make the arrangement functions of `LibraryOps` run between `beginSlideOp` and `endSlideOp` (in C++, so all callers get it).
**Test.** Delete a slide, create and delete an arrangement, undo three times: all back.
**Confidence: high** (run).

## F3 (functional). A countdown to midnight reads 00:00:00 all day
**ProPresenter.** Countdown to Time is meant for, among others, a New Year's countdown to midnight, and the default example counts down to
midnight (https://support.renewedvision.com/hc/en-us/articles/360050782494).
**OpenPresenter.** `timermath::value` (`src/app/timers.cpp:39`) is `target - seconds since 00:00 today`, never the next occurrence.
12:00 AM is second 0, so it is always past.
**Reproduce.** At 11:26: timer, Countdown to Time, `12:00` AM, Start: `00:00:00` (expected about 12:34). `9:00` AM: `00:00:00`.
By the same formula a target of 0:15 set at 23:50 reads zero instead of 25 minutes.
**Why it matters.** The watch-night countdown does not work at all; with Overrun on it shows a negative time.
**Fix.** A target that was already past when the timer was started or set is tomorrow's (or: past by more than 12 h wraps); keep the negative
overrun after the target is really crossed. At least 12:00 AM must mean the coming midnight.
**Test.** `value()` with now = 23:50 and target 0:00 gives 600.
**Confidence: high** for 12:00 AM; which rule ProPresenter uses for other past times has no source.

## U1 (behaviour). Search misses lyrics over a typographic apostrophe or an accent
**ProPresenter.** No source.
**OpenPresenter.** Plain case-insensitive `contains` (`src/app/search.cpp`, `all`).
**Reproduce.** Import a song with the line `Señor, you don’t let go` (curly apostrophe, as word processors and many lyric sites write it).
`QuickSearch.search`: `don't let` (typed on a keyboard) 0 results, `don’t let` 1; `senor` 0, `Señor` 1.
**Why it matters.** The song asked for during a service is "not in the library".
**Fix.** Fold both sides: NFD, drop combining marks, map ’ ‘ to '. Snippet position from the folded text.
**Test.** The four queries all give 1.
**Confidence: high** (run).

## U2 (behaviour). After a countdown ends, Start does nothing but turn into Stop
**ProPresenter.** The button toggles Start/Stop and Reset returns the timer to its settings (article of F3). No source on Start after the end.
**OpenPresenter.** `Timers::start` (`src/app/timers.cpp:374`) keeps the used-up time and `fired`; the ticker skips fired timers
(`timers.cpp`, `!r.running || r.fired`), so it never stops again.
**Reproduce.** Countdown 0:01, Start, wait: stopped, `00:00:00`. Start again (`Timers.toggle`): running true, `00:00:00`, and it stays so.
**Why it matters.** Restarting a five-minute countdown looks broken: the button says it runs, the screen shows zero.
**Fix.** In `start`, if the timer has reached its end and has no overrun, reset it first.
**Test.** Expire, start: value is the duration again.
**Confidence: high** for the behaviour (run), medium on what ProPresenter does.

## Repairs
- F1: the title and the credits of a SongSelect text file become its CCLI data. Test: `songText` cases in `test_library`.
- F2: a change by other code than the editor (an arrangement, an action, a transition, a timeline...) is an undo step of its own and keeps the earlier
  ones; reading the file again from disk still ends the history. Test: `changesElsewhereAreSteps`.
- Found by that test: New, Duplicate, Delete and Rename on the slides in the editor recorded no undo step at all (`EditorOps::beginSlideOp` without a path).
- F3: a countdown to a time more than six hours past counts to tomorrow's. Six hours is our choice. Test: `timermath` cases in `test_controls`.
- U1: search ignores accents and the shape of apostrophes and quotes. Test: `searchForgivesAccentsAndApostrophes`.
- U2: Start on a countdown that ran out starts it again. Test: `startAfterTheEndStartsAgain`.
- From the list of known faults: Delete and Distribute leave locked objects alone (`lockedObjectsStay`), and the playlist scrolls to the item that Next
  moves to (`thePlaylistFollowsTheLiveItem`).
- From a minor point of round 14: a wrong date in the Calendar is put back without losing the name and description typed with it, and a click on
  another event saves the field being typed in. Test: `calendarKeepsWhatIsTyped`.
