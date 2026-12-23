# Audit round 31: OpenPresenter vs ProPresenter

Runs: build of the last commit, throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary data,
silent sound files.
Clicks and keys were synthesized; playlists, timers, messages and audio tracks were set up and started by calling the
functions. The countdown values around midnight come from calling the timer arithmetic (the clock was not changed).
Areas: the slide menu on several slides, the audio bin running by itself, countdowns and messages, typing in editors.

## F1 (functional, high). "Actions & Go to Next Timer…" and "Transition…" change only the right-clicked slide of a selection
**ProPresenter.** Select all the slides to be timed, right-click one of them and choose Go to Next Timer (Renewed Vision,
ProPresenter 6 guide, https://learn.renewedvision.com/propresenter6/the-features-of-propresenter/go-to-next-timer ; from a
search summary, page not opened). No source found for ProPresenter 7, or for transitions on several slides.
**OpenPresenter.** `openActions(cue)` opens the window with no selection (`src/qml/SlideGrid.qml:90`, `:303`), although the
window takes one and `Edit Action` on the same menu passes it (`src/qml/ActionsSlideWindow.qml` `open`). "Transition…" passes
one cue only (`src/qml/SlideGrid.qml:304`, `src/qml/TransitionWindow.qml:37`).
**Reproduce.** Ctrl+click slides 2, 3 and 4. Right-click slide 3, "Actions & Go to Next Timer…", type 5, Return. Then
right-click slide 3 again, "Transition…", click Dissolve.
**Observed.** The window is titled `Slide Actions — 3` (not the selection count). Go to Next seconds of slides 2/3/4:
0 / 5 / 0. Transition of slides 2/3/4: none / Dissolve / none. The three slides stay outlined as selected, and nothing says
that only one was changed.
**Why it matters.** A loop of announcement or walk-in slides timed this way stops at the first slide that has no timer.
The other menu entries (Label, Group, Enable, Add Action) do act on the selection.
**Fix.** Pass `targets(cue)` to both; the transition window applies its change to each, in one undo step.
**Test.** Three selected slides, set the timer and the transition from the menu: all three have them, one undo removes each.
**Confidence: high** (run).

## F2 (functional, medium). Duplicate gives two slides the same hot key
**ProPresenter.** No source found. The program's own rule is one slide per key (`src/app/slideops.cpp:139`, `:152`).
**OpenPresenter.** Copy and paste clear the hot key; `duplicateSlide` / `duplicateSlides` copy the cue with it
(`src/app/slideops.cpp:101-105`, `:127-132`).
**Reproduce.** Give slide 2 the hot key Q (set by calling `setHotKey`), then right-click it, "Duplicate".
**Observed.** Slides 2 and 3 both show the `Q` badge and both store key code 17. Pressing Q takes slide 2 only.
**Why it matters.** The duplicate is usually the one that gets edited; its badge promises a key that fires the old slide.
**Fix.** Clear the hot key in the duplicate, as copy does.
**Test.** Duplicate a slide with a hot key: exactly one slide has it.
**Confidence: high** (run).

## F3 (functional, medium). A "clear after timers" message with a countdown to a past time stays on screen the second time
**ProPresenter.** No source looked up; a message set to clear when its timers end should behave the same each time it is shown.
**OpenPresenter.** When a countdown to a time of day reaches its end, the timer is marked `fired`. Start does not reset that
mark for this timer type (`src/app/timers.cpp:383`), and a marked timer is skipped by the ticker (`:212`), so `expired` is
never sent again and `src/app/messages.cpp:424` is not reached.
**Reproduce.** Timer "Doors", Countdown to Time, one hour ago (24h). Message `Starts in {Doors}`, clear type "after timers".
Show it, wait, show it again.
**Observed.** First show: gone within 1.5 s. Second show: still on air after 1.5 s as `Starts in 0:00`, timer "running".
**Why it matters.** `0:00` stays in front of the audience until someone clears it by hand. By the code, the mark also
survives to the next day in a program left running, until Reset (read, not run).
**Fix.** Clear `fired` in `start()` for a countdown to a time whose target has not been reached, and send `expired` again (or
do not show the message) when it has.
**Test.** Show the message twice after the target: it leaves both times.
**Confidence: high** (run).

## U1 (behaviour, medium). An audio playlist stops at a track whose file is gone, and still shows the previous track as playing
**ProPresenter.** No source found for a missing file in an audio playlist.
**OpenPresenter.** `playAction` returns at once when the file cannot be found (`src/app/audiobin.cpp:311`). Coming from
`onEnded` (`:367-384`), nothing else is tried and `m_playingItem` keeps the finished track.
**Reproduce.** Playlist of three 1 s tracks, "next" behaviour. Play the first: all three play. Delete the second file, play
the first again, wait 3.5 s.
**Observed.** No sound after track 1; track 3 never starts. The panel's data still has `one` as playing (`playing = true`,
player stopped). Track 2 is marked missing.
**Why it matters.** Walk-in music falls silent after one song, while the bin looks as if it were still running.
This is not the known matter of renamed files and playlists: the other tracks are there and are not reached.
**Fix.** Skip to the next track that can be found (once round at most); if there is none, clear the playing mark.
**Test.** Middle file missing: the third plays.
**Confidence: high** (run; the panel itself was not inspected by eye).

## Covered without a finding to report
Run:
- Enable / Disable Slide on three selected slides by real click: all three change, one Ctrl+Z restores them, the live slide
  stays the live one.
- Stage Editor: typed a text object's content, clicked the other object on the canvas: stored on the first one.
- Props Editor: typed a name and clicked another prop, typed a name and closed the window: both stored on the right prop.
- Audio playlist with all files present, "next": runs to the third track by itself.

Not run: the other slide menu entries on several slides; playlist items with another arrangement; live output after menu
changes; cut, copy and paste between songs; audio action on a slide; video end behaviours; Clear to / Clear Media during a
fade; transport buttons; elapsed timers; the stage output and the panel second by second; theme editor; audio cue in the
Media Inspector.

## Side notes (not counted)
- Countdown to Time with Overrun, target 23:55: at 23:59:59 it reads `-00:04:59`, at 00:00:00 `23:55:00`
  (`src/app/timers.cpp:43-44`; arithmetic called with these times, not watched live).

## Repairs
- F1: both windows get the selection, like the other entries of the menu. The transition window says for how many slides it is.
  One undo takes the change back. Test: `slideMenuIsForTheSelection`.
- Found on the way: a field that was left as it was recorded an undo step that undid nothing, so the first Ctrl+Z after closing
  the window seemed dead. Steps without a change are no longer kept.
- F2: a slide that is put in anywhere has no hot key. Same test.
- F3: a countdown to a time ends again each time it is started, and is ready again when the next day's comes. Test:
  `messageForATimeThatIsPast` (the next day was not run).
- U1: an audio playlist passes over tracks whose file is gone; when none is left nothing is shown as playing. Test: `audioBinCues`.
- Side note (overrun over midnight) is left as it is.
