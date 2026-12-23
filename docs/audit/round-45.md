# Audit round 45: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp` and the built program started
on a throw-away workspace, offscreen platform, temporary data, API on localhost. Line numbers are those of the untouched files
under `src/`. No vendor source was found or used for ProPresenter's behaviour on any finding below.

## F1 (functional, high). A damaged playlist file shows no playlists, says nothing, and the next change overwrites it
**ProPresenter.** No source.
**OpenPresenter.** If `Playlists/Library` cannot be parsed, an empty document is made in its place without a message
(`src/app/appcontroller.cpp:315-323`); the next change saves it over the file (`savePlaylists`, `:327-334`). The screens and
stage-layout files are copied aside first when unreadable (`src/app/screens.cpp:240`, `src/app/stage.cpp:194`); this one is not.
**Reproduce.** Three playlists (Sunday Service with two songs, Youth Night, Christmas). Quit. Cut the last 20 bytes off
`Playlists/Library` (756 bytes). Start. Make one new playlist.
**Observed.** At start the Playlists list is empty and nothing is said; the file is still there (736 bytes). After the new
playlist the file is 119 bytes and holds only the new one. No copy exists.
**Why it matters.** A broken sync or a full disk costs one start; the first click afterwards costs every playlist for good.
**Fix.** When the file exists and does not parse, copy it aside as the screens file is, and say so in Notifications.
**Test.** With a cut file, a new playlist leaves a copy of the cut file and there is a notification.
**Confidence: high** (run). The same pattern, by reading only, in the files read with `ctl::load` (Media, Audio, Macros, Props,
Messages, Timers, Calendar, ClearGroups, KeyMappings).

## F2 (functional, medium). In a library without write permission, New Presentation and Duplicate do nothing, without a word
**ProPresenter.** No source.
**OpenPresenter.** `newPresentation` returns an empty path when the save fails and posts nothing
(`src/app/appcontroller.cpp:173`); the callers just stop (`src/qml/MainMenu.qml:59`, `src/qml/LibraryPanel.qml:589-590`).
`duplicatePresentation` does the same (`:294`).
**Reproduce.** Remove write permission from the library folder. Press Ctrl+N. Duplicate a song.
**Observed.** Ctrl+N: the selection stays on the open song, Notifications is empty. Duplicate (called, not clicked): returns an
empty path, Notifications is empty.
**Why it matters.** The command looks dead; the operator cannot tell that the disk or share is the reason.
**Fix.** Report the failed save through `Notifications::saved`, as other saves do.
**Test.** Both calls add a notification when the folder is read-only.
**Confidence: high** (run).

## F3 (functional, medium-low). A 12000x9000 PNG is never shown, and nothing says why
**ProPresenter.** No source.
**OpenPresenter.** Qt refuses to decode it (over its 256 MB image limit; `sourceSize` does not help for PNG,
`src/qml/MediaView.qml:96-102`). No notification is posted and the allocation limit is not raised anywhere.
**Reproduce.** Put a 12000x9000 PNG in the media folder and trigger it.
**Observed.** Black thumbnail; the media layer counts as on (Clear Media lit) and the preview has no picture. Only the terminal
says `Rejecting image as it exceeds the current allocation limit of 256 megabytes`. The same size as a JPEG shows correctly.
**Why it matters.** A large graphic from a designer puts nothing on the wall, during the service.
**Fix.** Raise the limit with `QImageReader::setAllocationLimit` (or scale while reading) and post a "media" notification when
a picture cannot be read.
**Test.** A PNG of that size has a non-empty thumbnail, or a notification names it.
**Confidence: high** (run). A 0-byte picture and an undecodable video are just as silent (black cue).

## U1 (behaviour, medium). "Other…" group and "Text Token…" open without a cursor, and Enter does nothing
**ProPresenter.** No source.
**OpenPresenter.** Neither dialog gives its field the focus or accepts on Enter (`src/qml/SlideGrid.qml:328-336`,
`src/qml/MessagesPanel.qml:94,221-227`). The rename dialogs do both.
**Reproduce.** Right-click a slide > Group > Other…; type `Vamp`, press Return. Show Controls > Messages > a message > the token
button > Text Token…; type `Name`, press Return.
**Observed.** Focus is on the dialog, not the field. Nothing appears in the field, Return leaves the dialog open, the slide's
group stays `Verse 2` and the message text stays `Hi `. Escape closes. The "Other Group" field (220 wide) also sticks out of its
box on the right.
**Why it matters.** The operator types a name blind and nothing happens.
**Fix.** `onOpened: field.forceActiveFocus()`, `onAccepted: dialog.accept()`, and no fixed width wider than the dialog.
**Test.** Typing and Return after each command does the change.
**Confidence: high** (run by real clicks and synthesized keys; screenshot seen for Other Group).

## U2 (behaviour, medium-low). A damaged .pro in the library looks like any song and opens as nothing
**ProPresenter.** No source.
**OpenPresenter.** `DocStore::get` returns null when the file does not parse, without a message (`src/app/docstore.cpp:32`).
**Reproduce.** A `.pro` cut to 700 bytes in the library; open it.
**Observed.** It is listed normally; its view has the title and no slides; Notifications gets no badge. Not the same as round 37,
which was about import.
**Why it matters.** A broken file is found when its song is due, and looks like an empty song.
**Fix.** A notification, and a line in the empty view saying the file cannot be read.
**Test.** Selecting the file adds a notification.
**Confidence: high** (run, screenshot).

## U3 (behaviour, low). Enter does nothing in question and message boxes
**ProPresenter.** No source; a default button on Enter is the usual desktop convention.
**OpenPresenter.** The shared dialog gives no button the focus and no Return handling (`src/qml/Dialog.qml:5-27`).
**Reproduce.** Open Delete Playlist, Delete Library, About, or "Could Not Complete"; press Return.
**Observed.** The box stays. Escape closes it.
**Why it matters.** A clicker-and-keyboard operator has to take the mouse to dismiss an error.
**Fix.** Return accepts message boxes (OK); for destructive questions choosing No as default is safer.
**Test.** Return closes an OK box.
**Confidence: high** (run; the dialogs were opened by calls).

## Covered without a finding to report
Run:
- Point 1: 32 dialogs of the program opened by calls. Escape closed every one in the main window; the show did not move under any
  of them; rename, new presentation and arrangement name boxes had the cursor and took Return. (The two in Settings stayed open and
  let Right through, but the keys were sent to the main window, a different window; not counted.) Alt, Alt+F, arrows, Escape and
  Alt+P work the menu bar and give the keys back.
- Point 2: timer start, reset while running (stays running from the full time), end without overrun, increment after the end and
  while stopped; message trigger with a token value, a value containing `{` and `%1`, clear layer; clear slide layer and status.
  Looks, clear groups and stage lists answer. No fault seen.
- Point 3: in Slide Actions, after typing in Name one click on another action row selects it and the name is saved.
- Point 4: the program starts with a truncated, a garbage and an empty `.pro`, a 240-letter name, a name with emoji, quotes, `%`,
  `#` and `?`, a theme file of 0 bytes, a 0-byte PNG, an undecodable .mp4 and the huge pictures; names are listed as written.
- Point 5: 900 slide steps with a windowed audience output, a media change every fifth step, a message toggled and an elapsed
  timer running. RSS 359 MB at the start, 420 MB at step 100, 422 MB at steps 300 to 900; average step 10 to 14 ms, worst 58 ms;
  object and window counts unchanged.

Not run: network triggers and timers while a dialog is open; API macros and props (none existed), look change and stage message;
point 3 for Audio Bin, editor number fields, Capture and Bible options; a playlist file replaced while the program runs; a theme
that parses but has no slides; a cut file among the `ctl::load` ones.

## Repairs
- F1: a file that is there and cannot be read is copied aside as `<name>.damaged-<date>` before anything is saved over it, and
  Notifications says so. Done in one place for the playlists and every file read with `ctl::load`; the screens and stage files,
  which were copied before, now say it too. Test: `damagedFilesAreKeptAndTold` (playlists; the others share the code).
- F2: a presentation that cannot be created is told (New, Duplicate, and the one made from Bible verses). Same test, New only.
- F3: the limit for one picture is 1 GB instead of 256 MB; a picture that cannot be shown is named in Notifications. The PNG of
  12000 x 9000 was shown in the program on an invisible display; the test covers the notification.
- U1: both dialogs start in their field and Return accepts. Test: `returnWorksInDialogs` (Other Group; the token's was not run).
- U2: a damaged presentation is named in Notifications when it is opened. The empty view itself still says nothing.
- U3: Return closes a box that has only OK. Questions still need a click or Escape. Test: `returnWorksInDialogs`.
