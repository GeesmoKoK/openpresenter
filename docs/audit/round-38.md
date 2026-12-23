# Audit round 38: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary
data, silent files only. Where clicks and keys are named they were synthesized; the rest was done by calling functions.

## F1 (functional, high). A timeline cue that fires while another playlist item is being looked at stops the service at the end of that song
**ProPresenter.** A timeline triggers its slides at the set times (Renewed Vision support article 55087512188947, "Using Timelines
in ProPresenter", read through a summarising fetch). It says nothing about another item being selected; no source for that part.
**OpenPresenter.** The timeline calls `trigger(path, cue)` with no item (`src/app/timeline.cpp:288`). `trigger` takes the item from
the selection only when the selected file is the same (`src/app/appcontroller.cpp:716-721`), so otherwise the live slide belongs to
no playlist item.
**Reproduce.** Playlist: Amazing Grace, Holy Holy Holy. Click slide 1 of item 1. Timeline with a slide cue (slide 2) at 0.5 s, Play.
Select item 2 before the cue fires. After it fires, press Right to the end of the song and once more.
**Observed.** The cue fires (slide 2 live), but Right stops on the last slide (row 6 of 7), live item still 0: it never goes on to
Holy Holy Holy. Control without a timeline, item 2 selected the same way: Right goes on into Holy Holy Holy.
**Why it matters.** Looking ahead at the next song is normal while a track drives the slides; the clicker then dies at the last line.
**Fix.** Remember the item (and arrangement) the timeline was started in and pass it to `trigger`.
**Test.** The steps above end in item 2.
**Confidence: high** (run; the slide clicked and Right keys synthesized, timeline and selection set by calls). That the item's own
arrangement is lost too, the document's being used, follows from the same lines: read, not run.

## F2 (functional, medium). Deleting a slide in a theme moves the default theme and the Bible theme onto another slide
**ProPresenter.** No source. Changing one layout should not reassign what another setting points to.
**OpenPresenter.** The default theme and the Bible theme are stored as "file#index" (`src/app/themes.cpp:162`, used at `:171` and
`src/app/bible.cpp:629`). Looks store the slide's id and are not affected.
**Reproduce.** Theme with Lyrics, Title and Text, Lower Third. Default = Title and Text. Theme editor, right-click Lyrics > Delete.
**Observed.** Default is now `#1` = **Lower Third**; Ctrl+Z puts it back. With Bible theme `Big/Theme#2` (Lower Third), deleting a
slide leaves `#2` in a theme of two slides, where there is no slide.
**Why it matters.** New songs silently come out as lower thirds, or the Bible loses its theme, after tidying a theme.
**Fix.** Store the slide id, as Looks do (or rewrite the indexes on delete, insert and duplicate).
**Test.** After the delete the default is still Title and Text and the Bible slide is still Lower Third.
**Confidence: high** (run, menu clicked; default and Bible theme set by calls). That an unfound index gives unthemed verses, and
that New Slide or Duplicate in a theme shifts the indexes too, is read, not run.

## F3 (functional, low-medium). A looping timeline is silent from the second pass when its audio is shorter than the timeline
**ProPresenter.** No source on looping with audio.
**OpenPresenter.** At the loop point the timeline only seeks the audio to 0 (`src/app/timeline.cpp:266`); a track that has ended is
not started again.
**Reproduce.** Timeline 3 s, 1 s silent WAV as its audio, Loop on, Play.
**Observed.** First pass: audio playing. After 1 s it ends; on the second and third passes the position is 0, `audioPlaying` false,
while the playhead and cues keep looping.
**Why it matters.** A pre-service loop with music runs on without it.
**Fix.** At the loop point play the audio action again when it is no longer playing.
**Test.** The audio is playing in the second pass.
**Confidence: high** (run, Play clicked; settings by calls).

## U1 (behaviour, low-medium). Color Triggers it cannot read are erased without a word, with the ones that were there
**ProPresenter.** Not looked up. Silently dropping input is a fault in any case.
**OpenPresenter.** `parseTriggers` clears the list first and skips what it cannot read (`src/app/timers.cpp:120-126`).
**Reproduce.** Stage Editor, timer object, Color Triggers holding `1:00 green`; replace it with one of the texts below.
**Observed.** `0:30 yellow, 0:10 red` is kept. `0:30 yellow; 0:10 red`, `0:30 amarillo, 0:10 rojo` and `yellow 0:30` each leave
the field empty; the old trigger is gone.
**Why it matters.** The speaker's timer no longer turns red, and nobody is told.
**Fix.** If any part cannot be read, keep the previous triggers and say which part; accept `;` too.
**Test.** The four texts.
**Confidence: high** (run through `StageLayouts.setElement`, which the field calls on end of editing; the field was not typed in).

## U2 (behaviour, low). One click on the timeline's audio file name removes the audio
**ProPresenter.** The article above says how to add the audio track, not how to remove it.
**OpenPresenter.** The toolbar button shows "♪ file" and its click removes the track (`src/qml/TimelinePanel.qml:71`); only a
tooltip says so. The track itself has Replace and Remove in its right-click menu.
**Reproduce.** Timeline with audio, click the button with the file name.
**Observed.** Audio gone at once; Ctrl+Z brings it back.
**Why it matters.** A button that reads like a label (or "change file") takes the song's track away, noticed at Play.
**Fix.** Let the click open the same Replace / Remove menu.
**Test.** A click leaves the audio in place.
**Confidence: high** (run, clicked and Ctrl+Z typed).

## Covered without a finding to report
Run:
- Stage: a layout with chord chart and timer on a live chord song (picture looked at): chords over their words; the timer object
  moved while shown follows; a red trigger colours the countdown.
- Media Bin: with a filter, click triggers, Delete removes only the shown cue, Ctrl+Z brings it back. A video loops by default;
  set to Stop and triggered again it stops at its end.
- Macro editor: a delay typed and not confirmed, then Move Down or Remove clicked: saved to the right action.
- Arrangement: deleted while on air from the library: the live slide keeps its place in the master order, Right goes on.
- Timeline: a cue dragged in time with the mouse (nothing fires). With a 90 s audio and the default 1:00 length it stops at 1:00:
  not counted, the article above says the operator lengthens the timeline by hand.
- Theme editor: delete a slide and Ctrl+Z.

Not run: theme changed after it was applied, media rename, sort, and next; macro that calls itself (by the code it stops after
nine levels, `src/app/actions.cpp` `m_depth`); slide actions add/edit/remove (covered by the existing test `slideMenuActions`, not
run here) and copy to another slide; arrangement rename and change on air; timeline record; print to PDF, text export, PowerPoint
and text import from the menu and their cancelling.

## Repairs
- F1: a timeline keeps the playlist item, with its arrangement, that was selected (or live) when it started. Test:
  `timelineKeepsItsItemAndItsSound` (the live item; the Right key at the end of the song was not run again).
- F2: the default theme and that of the Bible also store which slide they are, and follow it. When that slide is deleted there is
  no default. Test: `alternateTheme`.
- F3: audio that ended starts again with the next pass. Test: `timelineKeepsItsItemAndItsSound`.
- U1: triggers that cannot be read leave the old ones, and Notifications says which part it was; ";" is accepted. Test:
  `timerColorTriggers` (the reading; the notification has no test).
- U2: the button opens Replace / Remove. Test: `timelineShowsItsAudio`.
