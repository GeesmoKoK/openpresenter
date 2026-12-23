# Audit round 30: OpenPresenter vs ProPresenter

Runs: build of the last commit, throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary data.
Drops were system drag events sent to the window (they do not test the start of a drag). Keys, clicks and the chip drag were
synthesized mouse and key events. Much of the set-up (playlists, bin cues, slide actions, messages) was made by calling the
functions.
Areas: media drops and the timeline, typing in tool windows, a small service on windowed outputs, undo.

## F1 (functional, high). A Media Bin cue dropped on a playlist loses what was set on it: a foreground becomes a background
**ProPresenter.** A media item is set to Background or Foreground on the item itself (Renewed Vision, "What's the difference
between Backgrounds and Foregrounds…",
https://support.renewedvision.com/hc/en-us/articles/360011694154 ; from a search summary, page not opened). No source found
that says what a playlist keeps; changing the layer without a word is a fault in any case.
**OpenPresenter.** Only the file path is taken from the bin cue (`src/qml/LibraryPanel.qml:30-36`), and the playlist makes a
new default cue from it (`src/app/appcontroller.cpp:479-496`, `mediacue::make(f)`).
**Reproduce.** In the Media Bin set a picture to Foreground and rename it `Welcome loop`. Open a playlist, drag the cue into
its item list, click the new item.
**Observed.** The item is called `red` (the file name), and what goes on air has `foreground = false`.
**Why it matters.** The cue behaves on Sunday unlike the one that was prepared: another layer, other clearing. By the code
loop, in/out points, rate, effects and transition are dropped the same way (read, not run).
**Fix.** For a drop from the bin, copy the cue's action (new uuid) and its name, as the drop on a slide does; keep the
file-based path for files from the file manager.
**Test.** A renamed foreground cue with a changed setting, dropped on a playlist, keeps name, layer and setting.
**Confidence: high** (run).

## F2 (functional, medium). The first drop on an empty timeline shrinks the ruler; several cues land in reverse order
**ProPresenter.** Media is added by dragging it onto the timeline, and the length is set by dragging the end or typing it
(Renewed Vision, "Using Timelines in ProPresenter",
https://support.renewedvision.com/hc/en-us/articles/55087512188947 ; search summary, page not opened).
**OpenPresenter.** A presentation without a timeline has duration 0, which the panel draws as 60 s
(`src/qml/TimelinePanel.qml:18`). The first insert sets the duration to the cue's time + 1
(`src/app/timeline.cpp:113-120`). Several dropped cues each read `d.x / root.pps` (`src/qml/TimelinePanel.qml:117`), and
`pps` has changed after the first one.
**Reproduce and observed.**
- New timeline (ruler 0 to 1:00). Drop one cue about a quarter along. It is stored at 15.86 s, which is right for the ruler
  shown, then the ruler becomes 0:16 and the chip jumps to its far right end (x 300 dropped, chip drawn at x 920).
- Another presentation, new timeline, drop two selected cues `red,blue` at once. Result: `blue` at 5.5 s, `red` at 15.9 s.
  The code means them to be 1 s apart in the chosen order.
**Why it matters.** The cue is not where it was put, the minute one was laying out is gone, and a sequence plays backwards.
**Fix.** When the duration is unset, store the 60 s the panel shows before inserting; compute the drop time once, before the
loop.
**Test.** On an empty timeline drop two cues: times t and t+1 in order, duration 60.
**Confidence: high** (run). The first insert from the right-click menu goes through the same function (read, not run).

## U1 (behaviour, medium). A media cue or a media file dropped on a playlist's name does nothing, silently
**ProPresenter.** No source found.
**OpenPresenter.** The playlist rows of the Library accept only `doc` and `playlist` drags (`src/qml/LibraryPanel.qml:235`);
the media keys are on the item list below only (`:388`, `:400`). Songs can be dropped on the name, media cannot, and Media
Bin playlists take both on their names.
**Reproduce and observed.** Drop a bin cue, then a picture file, on the playlist name in the Library: 0 items both times, no
message.
**Fix.** Accept the two media keys on playlist rows and pass the row's playlist id to `addMediaToPlaylist` (it takes one).
**Test.** Cue and file dropped on the name of a playlist that is not open: each adds one item to it.
**Confidence: high** (run).

## U2 (behaviour, low). A file dropped on "Content" goes into the current Media Bin playlist instead
**ProPresenter.** No source looked up.
**OpenPresenter.** The row's drop area is enabled for `Content` (`src/qml/MediaBin.qml:131-140`);
`setCurrent("content")` is refused (`src/app/mediaplaylists.cpp:219-221`), so `addFiles` adds to the playlist that was
current. A cue dropped there does nothing.
**Reproduce and observed.** Current playlist with 2 items, drop a picture on `Content`: the playlist has 3, the workspace's
`Content` folder is still empty.
**Fix.** Disable the drop on that row, or copy the file into the Content folder.
**Test.** A file dropped on `Content` changes no playlist.
**Confidence: high** (run).

## Covered without a finding to report
Run:
- Cue on a slide, between slides, on the empty area, files on each, their undo (the two existing media tests pass). Two cues
  on one slide make two new slides. Two cues on another bin playlist move there.
- Timeline: chip moved by mouse (4.46 s to 6.46 s), Ctrl+Z puts it back; playback fires two media cues at their times after
  a move. Chips have no resize handle.
- Type, then click another entry, and type, then close: Calendar name, Clear Groups name, CCLI title and author, Screens
  width and height, Media Inspector name (picture and video cues). Stored on the right entry. Stage Editor font size: kept
  after closing. Wheel over a focused number field (Screens width: no change; Stage font size: one step).
- Service on windowed audience and stage outputs: backgrounds from the bin on two songs, a message before the start, a
  macro that shows a prop, an announcement beside the show, then Space, Right, Down, F1 to F8. Layers cleared one by one and
  the outputs matched the state.
- Ctrl+Z after a file drop on a slide, a group change and an arrangement edit: each undid that step only.

Not covered: Props Editor names, theme editor, audio cue in the Media Inspector, Screens "Screen" tab, click to another
Stage Editor object while typing, wheel over other fields; slide badge and slide inspector after a drop not inspected by eye;
the pre-show message was plain text, not a running countdown.

## Side notes (not counted)
- After a presentation is renamed, Ctrl+Z does nothing: the rename is not undoable and the earlier group change can no longer
  be undone.

## Repairs
- F1: a cue from the Media Bin is copied into the playlist whole, with its name, layer and settings.
- F2: a new timeline is a minute long, as the panel shows it, from the first cue on; the place of several cues is worked out once.
- U1: the name of a playlist takes media cues and media files, like the list of its items.
- U2: the Content row takes no drops.
- Test: `mediaDropsKeepWhatWasSet`. Undo after a rename (side note) is left as it is.
