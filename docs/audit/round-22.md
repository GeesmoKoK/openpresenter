# Audit round 22: OpenPresenter vs ProPresenter

Runs: copy of the program, offscreen, fresh copies of the demo workspace, JavaScript through `--eval`, screenshots.
The functions behind menus and controls were called; no clicks or keys were sent.
Areas: library and playlist export and import into an empty workspace, media in/out points and play rate, deleting a
macro a slide refers to, large library and song, paste between songs.

## F1 (functional, high). Exporting a library to the same folder again keeps the old files and says nothing
**ProPresenter.** No source found on what its export does with existing files. An export that leaves old content in
place without a word is wrong in any case.
**OpenPresenter.** `exportLibrary` uses `QFile::copy`, which never overwrites, and only counts the successes
(`src/app/importers.cpp:1634-1642`). The dialog ignores the count (`src/qml/ImportExport.qml:129`).
**Reproduce.** Export library Default to an empty folder (15 files). Change the text of Amazing Grace slide 1. Export
Default to the same folder again. The first call returns 15, the second 0; the exported Amazing Grace does not contain
the new text, the one in the workspace does. No message either time.
**Why it matters.** A weekly backup, or the folder carried to the other computer, silently holds last week's words.
**Fix.** Replace existing files (write beside and rename, so a failed copy keeps the old one), and notify how many
files were written and which failed.
**Test.** After the steps above the exported file has the new text.
**Confidence: high** (run). Only the function was called, not the folder dialog.

## F2 (functional, medium). The transport counts to the end of the file, not to the out point
**ProPresenter.** Renewed Vision support (search extract only) says the Media Inspector's duration reflects custom
In/Out points. No source that states what the main transport shows.
**OpenPresenter.** The transport shows `duration - position` with the duration of the whole file
(`src/qml/PreviewPanel.qml:140`, `:170`). The stage Video Countdown uses `MediaEngine::remaining`, which honours the
out point (`src/app/mediaengine.cpp:443-447`), so the two screens disagree.
**Reproduce.** 30 s video, In 5 s, Out 12 s, trigger it, add Video Countdown to a stage layout. At 0:05 the transport
shows `-0:24` and the stage shows `0:07`.
**Why it matters.** The operator thinks there are 24 seconds left and the video ends after 7.
**Also.** Neither value takes the play rate into account: with rate 2 the transport showed `-0:28` and the stage `0:29`
near the start of the 30 s video, which has about 14 s of real time left. Whether ProPresenter divides by the rate was
not checked.
**Fix.** The transport takes its remaining time (and the slider its end) from the out point.
**Test.** With the settings above the transport reads `-0:07` at 0:05.
**Confidence: high** (run, seen).

## U1 (behaviour, low). A slide action whose macro was deleted looks normal and does nothing, without a word
**ProPresenter.** No source found.
**OpenPresenter.** The slide keeps the macro badge and the action "Macro: Walk In". `Macros::trigger` returns silently
when the macro is not found (`src/app/macros.cpp:176-179`; called from `src/app/actions.cpp:595`). A missing
presentation or playlist action, in the same function, posts "Not found, nothing was started" (`:561`). From the code,
timer, prop and message actions are silent in the same way (`:571-594`).
**Reproduce.** Create macro "Walk In", add it to a slide, delete the macro, trigger the slide. Badge still shown, unread
notifications 0 before and after.
**Why it matters.** The operator relies on the badge; the lights, timer or clear it stood for never happens.
**Fix.** Use the existing `notFound` message for macro (and timer, prop, message) targets that no longer resolve.
**Test.** Triggering that slide posts one notification naming the action.
**Confidence: high** for the macro (run, seen); timer, prop, message read only.

## Covered without a finding to report
- 2015 presentations and a 300-slide song: import, selection and triggering took at most a quarter of a second.
- Playlist export with media, imported into an empty workspace: the items are present, none missing.
- Copy of two slides into another song: they arrive (cue list checked, their place on screen not looked at).
- On Click builds: read only, no finding. Stage and audience during builds were not compared on screen.
- Not covered: windowed output closing and reopening, auto-advance loops, props and messages with timers, calendar
  events, undo across several kinds of change, deleting a look or a stage layout that is referred to.

## Side notes (not counted)
- Media in a playlist export made with "copy" lands, after import, under `Media/Imported/<name>/` followed by the whole
  folder path of the computer it came from.

## Repairs
- F1: an export replaces the files of an earlier one, each whole or not at all; what could not be written is told in Notifications.
  Test: `exportingALibraryAgainReplacesTheFiles`.
- F2: the transport and its slider end at the out point. The play rate is still not taken into account. Test: in the announcements transport test.
- U1: actions for a macro, timer, prop, message or clear group that is gone say so. The badge stays. Test: `actionsWithoutTargetSaySo`
  (clear groups not covered).
