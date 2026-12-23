# Audit round 23: OpenPresenter vs ProPresenter

Runs: copy of the program, offscreen, fresh copies of the demo workspace, JavaScript through `--eval`, screenshots.
The functions behind menus and controls were called; no clicks or keys were sent.
Areas: message timers, calendar, Go to Next and loop, deleting looks / stage layouts / media playlists that actions
refer to, playlist templates, windowed output, smart media playlist, media bin, undo.

## F1 (functional, medium). Skip Next does nothing for an event that does not repeat, and the event runs
**ProPresenter.** Skip Next is this program's own control; no ProPresenter source found (one web search).
A button that is offered and then ignored is wrong in any case.
**OpenPresenter.** The button is enabled for every upcoming event (`src/qml/CalendarWindow.qml:93`). `excludeDate`
stores the date (`src/app/schedule.cpp:172`), but `occursOn` returns for a non-repeating event before it
looks at the excluded dates (`src/app/schedule.cpp:20`).
**Reproduce.** Calendar on. New event 3 s ahead, no repeat days, action "Timer T: reset and start". Press Skip Next.
The event is still upcoming with the same next time, and 5 s later timer T is running.
**Why it matters.** The operator cancels today's automatic start and it starts anyway, possibly in the middle of
something else.
**Fix.** Check the excluded dates before the non-repeating return (or disable the button for one-off events; skipping
is more useful).
**Test.** After Skip Next the one-off event is not upcoming and `check` past its time runs nothing.
**Confidence: high** (run; the function behind the button was called).

## U1 (behaviour, low). Look, stage layout and bin playlist actions whose target is gone are still silent
Round 22 U1 was repaired for macro, timer, prop, message and clear group. These kinds were left out.
**ProPresenter.** No source found.
**OpenPresenter.** These kinds are handed on as external actions or to the audio bin, and each receiver returns
without a word when nothing resolves: Audience Look (`src/app/screens.cpp:932-939`),
Stage Layout (`src/app/screens.cpp:944`), Media Bin Playlist (`src/app/mediaplaylists.cpp:474`), Audio Bin Playlist
(`src/app/actions.cpp:599`, `src/app/audiobin.cpp:342`).
**Reproduce.** Add a Look action to a slide, delete the look, trigger the slide: no notification (the only one posted
in that run came from a clear group action beside it). Same for a deleted stage layout, a deleted media playlist and
an audio playlist id that does not exist: unread notifications unchanged.
**Why it matters.** The slide still shows the action; the screens or the background music do not change.
**Fix.** The same "Not found, nothing was started" message where the target does not resolve.
**Test.** Each of these actions with a missing target posts one notification.
**Confidence: high** for look, stage layout, media and audio playlist (run). Mask with a missing target: read only.

## Covered without a finding to report
- Message with two timer tokens set to dismiss after timers: stayed while one ran, left when both had ended; shown
  again, the timers started over.
- Go to Next: a disabled slide is skipped, Loop to Beginning goes to the first slide, Clear Slide cancels the wait.
- Calendar event that starts a playlist: the first presentation under the header went live.
- Playlist saved as template and made again: headers, colours, header timer and placeholder are there.
- Windowed audience output switched off and on again: live slide unchanged (the window's own close button not used).
- Deleting the stage layout assigned to a screen: the screen falls back to Current/Next.
- Smart media playlist: files of the folder listed in natural order.
- Undo of label and media put on a slide: each step came back. Hot key undo not judged (called outside the menu path).
- Not covered: slides with several builds (stage and audience compared), announcement loops, Quick Edit (window not
  captured), transitions per slide against global.

## Side notes (not counted)
- Next Background after the playing cue was removed from the media playlist starts again at the first cue, not at the
  one that followed it.
- Next Background steps through the playlist that is selected in the bin, not the one that is playing: with a cue of
  "Walk-in" on screen and "Sermon" selected it put Sermon's first picture up. A Renewed Vision page for ProPresenter 6
  speaks of the "loaded" playlist, so this may be intended; not checked for ProPresenter 7.
- A Stage Layout action reads just "Stage Layout", without the layout's name.

## Repairs
- F1: a skipped event that does not repeat does not run; with another time it counts again. Test: in the calendar test of `test_controls`.
- U1: the same message for looks, masks, stage layouts, media and audio playlists that are gone. Test: `actionsWithoutTargetSaySo`.
- Side note: a Stage Layout action names its layouts now. The two about Next Background are unchanged.
