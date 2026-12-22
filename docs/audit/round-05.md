# Audit round 05: OpenPresenter vs ProPresenter

Date: 2026-12-22. Binary: `build/openpresenter` as it was, not rebuilt. Runs used `QT_QPA_PLATFORM=offscreen`,
`--screenshot`, `--eval`, and their own `OPENPRESENTER_ROOT`, `XDG_CONFIG_HOME`, `XDG_DATA_HOME` and `XDG_CACHE_HOME`.
Scripts, test files and screenshots are in `scratch/audit5/` (`run.sh` uses `root/`, `run2.sh` uses `root2/`).
`console.log` only shows with `QT_FORCE_STDERR_LOGGING=1` and `QT_LOGGING_RULES=qml.debug=true` (both set in `run.sh`).

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | A calendar event (or macro) cannot reliably put a presentation or playlist on screen | functional | high |
| F2 | PowerPoint import drops speaker notes (also textless shapes and transitions) | functional | high |
| F3 | No way to bring a ProPresenter 6 install or its playlists across | functional | medium-high |
| U1 | The Presentation action's picker always shows the first presentation, not the chosen one | UI | high |
| U2 | No calendar icon on a playlist or presentation that has a scheduled event | UI | high |
| U3 | The timeline's Audio track stays empty after audio is added | UI | high |

---

## F1. A calendar event cannot reliably start a presentation or playlist

**ProPresenter.**
- "Schedule Playback With The ProPresenter 7 Calendar"
  (https://www.renewedvision.com/blog/schedule-playback-with-the-propresenter-7-calendar): the event's action selects
  a playlist, or a presentation inside a playlist, to start automatically (example: the announcement loop every Sunday
  at 8:00); Test starts it at once.
- https://learn.renewedvision.com/propresenter/other-features (search extract only, the host did not resolve): when a
  playlist is chosen, its first item is triggered.

**OpenPresenter.**
- "Library Playlist" action: the editor and the Add Action menu offer only the playlist, never an item
  (`src/qml/ActionListEditor.qml:165-169`, `src/qml/AddActionMenu.qml:20,44`). `src/app/actions.cpp:532-540` opens the
  playlist and starts only the item whose uuid equals `item`, which is empty. Nothing goes on air.
- "Presentation" action: `src/app/actions.cpp:541-547` looks the name up in `App.documents`, the library that happens
  to be open at that moment. With another library (or an empty one) open, nothing happens and nothing is reported.

**Reproduce.** `run.sh --eval "$(cat cal.js)"`: playlist with one item, event with a Library Playlist action, Test.
Result: `audiencePath=[] cue=-1 current=true` (playlist opened, nothing live). For the second case: Presentation action
with `target:''`, `targetName:'sermon'`; with library Default open, Test puts `sermon.pro` on air; with library Other
open, `audiencePath=[]`.

**Why it matters.** The pre-service loop is scheduled precisely so that nobody has to be at the desk. The screens stay
black.

**Fix.** (1) Library Playlist with no `item` starts the playlist's first presentation or media item. (2) Add an "Item"
picker after the playlist in the editor and menu, writing `item`/`itemName`. (3) Resolve a Presentation action across
all libraries, and post a notification when it cannot be found.
**Test.** In `tests/test_e2e.cpp`: fire a calendar event of each kind with another library selected and assert
`Screens.audiencePath`.

## F2. PowerPoint import drops speaker notes

**ProPresenter.** "Importing PowerPoint files Natively within ProPresenter"
(https://support.renewedvision.com/hc/en-us/articles/45377042213011-Importing-PowerPoint-files-Natively-within-ProPresenter;
read through search extracts, the page asks for a sign-in on direct fetch): from version 21, text, shapes, media, slide
notes, transitions and builds are preserved, with some exceptions (some transitions among them).

**OpenPresenter.** `imp::fromPptx` (`src/app/importers.cpp:523` onwards) never follows the slide's `notesSlide`
relation. `:573` (`if (sh.text.isEmpty()) continue;`) drops every shape without text that is not a picture (coloured
bars, boxes behind text). Transitions and builds are not read.

**Reproduce.** `in/sermon.pptx` has one slide with a text box, a red rectangle, a fade and the note
"PASTOR NOTE: read John 3". `run.sh --eval "LibraryOps.importFiles(['.../in/sermon.pptx'], false)"`, then
`strings root/Libraries/Default/sermon.pro | grep -c PASTOR` gives 0. The rectangle and transition losses were
confirmed in code only.

**Why it matters.** The preacher's deck arrives on Sunday with the notes he reads from the stage display. They are
gone without any warning.

**Fix.** Read `notesSlideN.xml` through the slide's relations (body placeholder only) into `slide.notes`, as the pro6
path already does (`:175-178`). Then keep filled textless shapes. Transitions can follow.
**Test.** Add a notes part and a filled shape to the pptx case in `tests/test_library.cpp`; assert both.

## F3. No migration from ProPresenter 6 (playlists, groups, settings)

**ProPresenter.** "Migrating ProPresenter Data from ProPresenter6 on the Same Computer"
(https://support.renewedvision.com/hc/en-us/articles/360041342734-Migrating-ProPresenter-Data-from-ProPresenter6-on-the-Same-Computer):
imports libraries, their playlists, media, and support files and settings (stage layouts, groups and labels, screen
configuration).

**OpenPresenter.** `File > Import` has File, PowerPoint and ProPresenter 22 Workspace only (`src/qml/MainMenu.qml`).
`importFiles` (`src/app/importers.cpp:884` onwards) accepts single `.pro6/.pro5/.pro4` documents, and nothing for
`.pro6pl`, `.pro6plx` or a ProPresenter 6 folder. The file dialog does not list them (`src/qml/ImportExport.qml:82`).

**Reproduce.** `LibraryOps.importFiles(['.../in/Default.pro6pl'], false)` returns `[]` (the file is a stub; no code path
exists for the extension).

**Why it matters.** A church moving from ProPresenter 6 gets its songs one selection at a time and loses every service
order.

**Fix.** "Import > ProPresenter 6…": pick the data folder, import all documents and `.pro6pl` playlists first; groups,
labels and stage layouts later. **Test.** A fixture folder with two `.pro6` files and a `.pro6pl`; assert the playlist
and its order.
**Note.** The article proves the migration exists; it does not prove that ProPresenter 7 opens a lone playlist file.

## U1. The Presentation picker always shows the first presentation

**ProPresenter.** The calendar action names the presentation the operator chose (calendar article above).

**OpenPresenter.** `src/qml/ActionListEditor.qml:162` gives every item `uuid: ""`, and the match at `:38`,
`x.uuid === root.act.target || (...)`, is true for the first item because the target is also `""`. So the box always
reads the first presentation of the open library.

**Reproduce.** `run2.sh` with `a-welcome.pro` and `sermon.pro`, an event with a Presentation action for `sermon`,
`CalendarSchedule.openWindow()`, `--shot-window Calendar`: `cal2.png` shows the row "Presentation: sermon" and the
picker "a-welcome".

**Why it matters.** The volunteer checking Sunday's schedule sees the wrong file, and may "correct" a right one.

**Fix.** Match by uuid only when the target is not empty:
`root.act.target ? x.uuid === root.act.target : x[nameKey] === root.act.targetName`. **Test.** e2e: open that editor and
assert the combo's `currentText`. Same `Picker` is used for Look and Mask ("None" has `uuid: ""`), so check those too.

## U2. No calendar icon beside scheduled playlists

**ProPresenter.** Same calendar article: once a playlist or a presentation in it is the event's action, a calendar icon
appears next to it.

**OpenPresenter.** `src/qml/LibraryPanel.qml` and the playlist item rows have no reference to `CalendarSchedule` (the
only QML users are `CalendarWindow.qml`, `MainMenu.qml:200` and `ShowControls.qml:18`).

**Reproduce.** Schedule a playlist, look at the sidebar: no mark.

**Why it matters.** It is the operator's only warning, outside the Calendar window, that this list will take over the
screens by itself.

**Fix.** Expose the set of playlist/item uuids used by upcoming events and draw the icon in those rows (only while the
calendar is enabled, or dimmed otherwise). Depends on F1 for items. **Test.** e2e: add the event, assert the icon.

## U3. The timeline's Audio track stays empty

**ProPresenter.** "Using Timelines in ProPresenter"
(https://support.renewedvision.com/hc/en-us/articles/55087512188947-Using-Timelines-in-ProPresenter): audio is added by
dragging the file into the timeline or right-clicking the Audio track, and it is shown on that track; media and actions
can also be dragged in.

**OpenPresenter.** Audio is a header button (`src/qml/TimelinePanel.qml:64`) and is stored in `audio_action`, which
`Timeline::cues` (`src/app/timeline.cpp:160` onwards) does not list, so the Audio row is blank. The insert menu has no
Audio entry, and the drop area (`:107-114`) refuses everything except Media Bin cues.

**Reproduce.** `Timeline.set(path,'audio','.../in/service.wav')`: `state.audio=service.wav`, `cues=[]`.

**Why it matters.** When timing slides to a backing track, the operator looks at the Audio row to see that the track
is there and how long it is against the slides.

**Fix.** Draw a full-width bar with the file name on track 2 from `state.audio` (right-click: Replace, Remove), accept
audio file URLs dropped on the panel, and add "Audio…" to the insert menu. No waveform needed. **Test.** e2e: set the
audio, assert the bar is visible; drop a wav, assert `state.audio`.

---

## Covered without a finding to report
- **Read in code:** Screens configuration window (all inspector tabs, add menu, arrangement), Looks window and toolbar
  popover, all Settings pages, `.pro6` importer.
- **Sources consulted, nothing solid:** edge blend and screen types (support article 360041879173), Looks (support
  article 360041407174).
- **Not covered:** Screens and Looks were not exercised in the running app with several screens or real displays; real
  timed firing of an event (only Test) and timeline playback were not run.

## Side notes (not counted)
- Settings > Screens has no "Show Performance Statistics On Screen" (article 360041879173).
- The `.pro6` importer reads only the background media cue; `RVTransition` and `RVTimeline` present in the Feature Test
  fixture are ignored. No source found for what ProPresenter 7 keeps, so not counted.

## Repairs
All six are repaired, with tests. F1, U1, U2, U3: `calendarStartsWithAnotherLibraryOpen`, `actionPickersShowTheChoice`,
`timelineShowsItsAudio`. F2: `pptxNotesShapesAndTransitions`. F3: `pro6FolderWithPlaylists`, `pro6PlaylistFiles`, `pro6ImportWindow`;
no real ProPresenter 6 playlist was available. Also: keys pressed in a tool window no longer run the show.
Left: an output window that has the focus gets the keys of a clicker, and does nothing with them.
