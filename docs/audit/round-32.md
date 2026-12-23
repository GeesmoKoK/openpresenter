# Audit round 32: OpenPresenter vs ProPresenter

Runs: build of the last commit, throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary data,
silent sound files, short test videos made with ffmpeg (no sound track).
Clicks and keys were synthesized; media and audio actions, delays, arrangements, timers and messages were set up by calling
functions, and one theme apply and one theme-slide rename were called the way the popover and dialog call them. Video
pictures were not looked at (the offscreen renderer draws none): state, position and fade level were read.
Areas: video and audio in a show, slides between songs and in an arranged playlist item, elapsed timers and messages, theme
editor and theme apply, undo after the recent repair.

## F1 (functional, medium). Clear Media and Clear Audio do not stop a delayed action of the slide: it starts afterwards
**ProPresenter.** No source found (searched for delayed actions and clearing).
**OpenPresenter.** A delayed slide action is dropped only after Clear All, or after Clear Slide (`src/app/actions.cpp:376-379`,
`:537`). Clear Media and Clear Audio are not counted. The Audio Bin does the opposite for its own delayed tracks
(`src/app/audiobin.cpp:52`).
**Reproduce.** Give a slide an audio action (or a background media action) with a delay of 1 s. Click the slide, and within
the second click Clear Audio (or Clear Media). Wait.
**Observed.** After Clear Audio the sound file is on the Audio layer and playing. After Clear Media the picture is on the
Media layer. Controls: Clear Slide in the same place stops the media; an Audio Bin track with the same delay stays silent
after Clear Audio.
**Why it matters.** The operator has just cleared the layer, and music or a background comes up by itself.
**Fix.** Keep a counter per layer (media, audio) that its clear raises, and check it with the two that exist.
**Test.** Delayed audio action, Clear Audio before it fires: nothing plays. The same for media.
**Confidence: high** (run).

## F2 (functional, medium). In an arranged playlist item, New Slide and Paste with nothing selected make slides that are not shown
**ProPresenter.** No source found.
**OpenPresenter.** With no selection there is no reference slide, and the new slide goes to the last group of the document
(`src/app/slideops.cpp:39-41`; `src/qml/SlideGrid.qml:79`, `:174`), whether or not the arrangement in view plays that group.
**Reproduce.** Song with groups Verse 1, Chorus, Bridge. Playlist item with an arrangement "Chorus, Verse 1". Deselect (the
selection was cleared by setting `selectedRow` to -1), then press the New Slide button; or copy a slide, deselect, Ctrl+V twice.
**Observed.** New Slide: the song goes from 4 to 5 slides, the arrangement still plays slides 1 and 0 only, the new one is in
Bridge. Paste twice: 4 to 6 slides, both copies in Bridge, none shown.
**Why it matters.** Nothing seems to happen, so the operator presses again; the song collects unseen slides, which appear in
Master and in other playlists.
**Fix.** With no selection, insert after the last slide of the view (its cue as reference).
**Test.** Arrangement without the last group, nothing selected, New Slide and Paste: the slide is visible at the end.
**Confidence: high** (run).

## U1 (behaviour, medium). Moving a slide with Cut and Paste takes its group away, also out of the arrangements
**ProPresenter.** No source found on whether a pasted slide keeps its group.
**OpenPresenter.** Copy keeps the cue but not its group (`src/app/slideops.cpp:135-141`); paste puts it into the group of the
slide it follows (`:36-56`, `:72-87`). Cutting the only slide of a group deletes the group and its arrangement entries
(`deleteSlide`). Slides cannot be dragged (known), so this is how a slide is moved.
**Reproduce.** "Amazing Grace" with an arrangement holding all four groups. Click the only slide of "Ending", Ctrl+X, click
slide 2, Ctrl+V.
**Observed.** The pasted slide is a "Verse 1" slide, the song has no "Ending" group, and the arrangement reads
"Verse 1, Verse 2, Verse 3". Two Ctrl+Z restore all of it. The same rule applies between songs: a slide pasted after a
Chorus slide becomes Chorus and loses its own name and colour (by the code; run only between two groups both called Verse 1).
**Why it matters.** A moved tag or ending silently changes group colour, group hot key and what the arrangement plays.
**Fix.** Let the clipboard carry the group; a pasted slide whose group differs from the reference's starts that group (the
file's own of that name, as `assignGroup` does). Whether this is wanted should be checked against ProPresenter first.
**Test.** Cut a group's only slide, paste elsewhere: the slide still has its group.
**Confidence: high** for the behaviour (run), **low** for what ProPresenter does.

## Covered without a finding to report
Run:
- Video, end behaviours Stop, Stop on Black, Stop on Clear, Fade to Black, Fade to Clear; Play after each end.
- Ended video: scrub with the slider, then Play: it goes on from there. Pause, the same slide again: stays paused.
- Background video, then a foreground video on the next slide, then Right.
- Clear Media at once after another video cue, and in the middle of the cross-fade: the layer stays empty.
- Go to Next after a foreground video: waits while paused, advances after resume, does not advance after Clear Media.
- Audio action on a slide: goes on over other slides and Clear Slide, starts again when its slide is clicked, Clear Audio ends it.
- Ctrl+C / Ctrl+V and Ctrl+X between two songs, undo in each song: both restored.
- Live slide while the first slide is deleted, disabled, or moved to another group, and after undo: the text on air and the
  next slide stay right.
- Elapsed timer 0:05 to 0:08 and countdown 0:02, started by one slide, both as tokens of one "after timers" message: values
  each second right, the message leaves when both have ended; shown again, then Stop and Reset on air.
- Theme editor: typed on one slide, clicked another: stored on the first; undo. Rename of a theme slide, undo.
- Theme on three selected slides from the slide menu and on a whole song with media: one undo restores.
- Audio Bin Inspector: Play Rate typed and window closed: stored on the right track.

Not run: loop and loop-for-count with in/out points; Clear to a layer by a Clear Group; skip buttons on a video; actions,
notes and transitions of a copied slide compared field by field; a live slide in an arranged item being edited; the stage
output itself (the timer values were read from the timers and the message preview); audio cue of a slide in the Media
Inspector.
Undo steps dropped as unchanged (point 5): no case found. Run: the changes above, each undone. Read only: the other callers
of `beginSlideOp` (arrangement strip, timeline, actions window, media drops) make their change to the presentation before the
call returns.

## Side notes (not counted)
- By the code, Clear Media during a video cross-fade restarts the fade of the older picture's sound from where it began
  (`src/app/mediaengine.cpp`, `show` with an empty source). Not listened to, not measured.

## Repairs
- F1: Clear Media and Clear Audio also stop the actions of their own layer that are still waiting; other layers go on. A clear
  that an action makes does not count, as before. Test: `clearingALayerStopsItsWaitingAction` (media both ways; sound by the
  same code, not run).
- F2: with nothing selected, New Slide and Paste go after the last slide of the view. New Slide of the menu (Ctrl+Shift+N) always
  went to the end of the song, also with a slide selected, and could not be undone in one step: it now does what the button does.
  Test: `newSlidesAreSeen`.
- U1: not changed. No source says what ProPresenter does with the group of a pasted slide.
