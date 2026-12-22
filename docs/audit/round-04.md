# Audit round 04: OpenPresenter vs ProPresenter

Date: 2026-12-22. Binary: `build/openpresenter` as it was, not rebuilt. Fixtures: `tests/fixtures/pro7/*.pro`,
`tests/fixtures/bible`. Test media made with ffmpeg: a 20 s video with silent sound, two silent WAVs, one PNG.
Screenshots and the runner are in `/tmp/claude-1000/s/368714180874/scratchpad/audit4/` (called `audit4/` below).
Runs used `QT_QPA_PLATFORM=offscreen`, `--screenshot`, and their own root, `XDG_CONFIG_HOME` and `XDG_DATA_HOME`.

```
run.sh <name> "<js>" [args...]     # writes <name>.png; CFG=<cfg> reuses a config, ROOTN=<dir> another root
```

`click.js` below is `(function(x,y,btn){...})`: a QtTest `mouseClick` at window coordinates, window 1600x960. It is used
as `"$(cat click.js)(x,y,Qt.RightButton)"`. Media are added with `MediaPlaylists.addFiles([...])` (`CFG=m`), audio with
`AudioPlaylists.createPlaylist('Walk-in'); AudioPlaylists.addFiles([...])` (`CFG=au`).

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Audio Bin tracks have no Inspector (no in/out, rate or fades) | functional | high |
| F2 | The Media Bin selects one cue only; Ctrl/Shift+click sends the cue live | functional | medium |
| F3 | The transport's go-to-end button has no "seconds from end" menu | functional | high |
| U1 | With the Media Bin's playlist column collapsed there is no playlist menu | UI | high |
| U2 | Audio playlists show no item count and no total time | UI | medium |
| U3 | Playing audio shows no level meters | UI | medium |

---

## F1. Audio Bin tracks have no Inspector

**ProPresenter.**
- KB "What is the Media Inspector"
  (https://support.renewedvision.com/hc/en-us/articles/7200487649299-What-is-the-Media-Inspector): the Inspector opens
  by right-clicking an item in the Media Bin, the Audio Bin or a presentation; it sets in and out points, delay and
  play rate "for audio and video files".
- "Working With Audio in ProPresenter 7" (https://www.renewedvision.com/blog/working-with-audio-in-propresenter-7):
  the audio inspector has a waveform to scrub, custom in and out points, playback behaviour and rate, and fade in and
  fade out for the clip.

**OpenPresenter.** The track's right-click menu is Play, Tune, Sound Effect, Playback, Rename…, Move Up, Move Down,
Remove (`src/qml/AudioBin.qml:88` onwards). `MediaInspector.qml` opens only a Media Bin cue or a slide's media
(`inspect(index)` and `open(path, cue)`). So a walk-in track with a long silent intro cannot be trimmed or faded.

**Reproduce.** `CFG=au run.sh f1 "$(cat click.js)(1430,465,Qt.RightButton)" --show-tab audio`; `f1_audio.png` (the
popup is drawn at the top left offscreen).

**Expected fix.** "Inspector…" in the track menu, opening the Media Inspector on the audio cue with Information,
Properties (in/out, rate, delay, playback, fade in/out) and Audio (volume), stored in the cue of the audio playlist
and obeyed by `MediaEngine` on the audio layer. A waveform may come later; per-channel routing is a known gap.
Files: `src/qml/AudioBin.qml`, `src/qml/MediaInspector.qml`, `src/app/audiobin.cpp`, `src/app/mediaengine.cpp`.

**Confidence: high.**

## F2. The Media Bin selects one cue only; Ctrl/Shift+click sends it live

**ProPresenter.** KB "What is the Media Inspector" (URL in F1): "When you inspect several items, you will see a
dropdown at the top left to show you which item you are inspecting." So several bin items can be selected and
inspected together. The page does not name the modifier keys, and no page was found that describes bulk changes
from the bin's menu.

**OpenPresenter.** The selection is one integer (`src/qml/MediaBin.qml:21`). The left click handler ignores modifiers
and always triggers (`MediaBin.qml:213-216`). Delete, Scaling, Layer, Move to Playlist and drag act on one cue.
Preparing ten new backgrounds (layer, scaling, move, delete) is ten rounds, and an attempt to Ctrl+click them during a
service puts each one on the screens. The Inspector's drop-down lists the whole playlist, not a selection.

**Reproduce.** `CFG=m run.sh f2 "<click cue 1 at (263,730); Ctrl+click cue 2 at (421,730); Shift+click cue 1>"`.
Log: after Ctrl+click `MediaEngine.current.name` is `still` (the second cue is on air). `f2_ctrl.png`.

**Expected fix.** Ctrl+click and Shift+click select without triggering (as the slide view already does). Menu actions,
Delete, drag and Inspector… act on the selection, with the Inspector's drop-down limited to it.
File: `src/qml/MediaBin.qml`.

**Confidence: medium.** Multiple selection is stated officially; its gestures and its bulk actions are inferred.

## F3. Go-to-end has no "seconds from end" menu

**ProPresenter.** KB "Understanding The ProPresenter User Interface"
(https://support.renewedvision.com/hc/en-us/articles/360041345954): the go-to-end button "can be adjusted by
right-clicking on it", "for how many seconds from the end you want to jump to" (-0, -10, -30, -60, -90). Operators use
it to cut a countdown video short while keeping its ending.

**OpenPresenter.** `src/qml/PreviewPanel.qml:132` calls `MediaEngine.toEnd(layer, 0)`; there is no right-click handler.
`toEnd` already takes an offset.

**Reproduce.** `CFG=m run.sh f3 "MediaPlaylists.trigger(0); $(cat click.js)(1389,399,Qt.RightButton)"`; `f3_end.png`:
no menu.

**Expected fix.** A right-click menu with -0, -10, -30, -60, -90 seconds, checkable and saved; the button then jumps to
that offset (`MediaEngine.toEnd(layer, ms)`), and its tooltip says which. File: `src/qml/PreviewPanel.qml`.

**Confidence: high.**

---

## U1. Collapsed Media Bin has no playlist drop-down

**ProPresenter.** Interface KB (URL in F3): "The playlist column is collapsible and also features a navigation
drop-down menu when it is collapsed."

**OpenPresenter.** The footer button hides the column (`src/qml/MediaBin.qml:40` and `:244`) and nothing replaces it:
the current playlist is not even named, and changing it means opening the column again.

**Reproduce.** `run.sh u1 "MediaPlaylists.createPlaylist('Loops'); $(cat click.js)(201,945,Qt.LeftButton)"`;
`u1_collapsed.png`.

**Expected fix.** When the column is closed, show in the footer a drop-down with the current playlist's name that lists
Video Inputs, Content and the playlists. File: `src/qml/MediaBin.qml`.

**Confidence: high.**

## U2. Audio playlists show no item count or duration

**ProPresenter.** "Working With Audio in ProPresenter 7" (URL in F1): "each playlist will show us how many items are in
it and how long they are."

**OpenPresenter.** A playlist row is an icon and a name (`src/qml/AudioBin.qml:38`). Times are shown per track only, so
"is the walk-in music long enough?" needs adding them by hand.

**Reproduce.** `CFG=au run.sh u2 "AudioPlaylists.play(0)" --show-tab audio`; `au2.png`: "Walk-in" alone, two tracks of
0:30 and 0:45.

**Expected fix.** Under or beside each playlist name, the number of tracks and the total time. Files:
`src/app/audiobin.cpp` (the `playlists` map), `src/qml/AudioBin.qml`.

**Confidence: medium.** One official post, not dated to the latest version.

## U3. No audio level meters

**ProPresenter.** Same post: clicking a track starts playback and shows level meters.

**OpenPresenter.** A playing track changes its icon and shows position / duration (`src/qml/AudioBin.qml:74`). There is
no meter anywhere: `meter`, `peak` and `QAudioBufferOutput` give nothing in `audiobin.*`, `mediaengine.cpp` and
`PreviewPanel.qml`. The operator cannot see whether sound is really leaving the program.

**Reproduce.** As U2; `au2.png`.

**Expected fix.** Stereo peak meters in the Audio Bin while the audio layer plays (`QAudioBufferOutput`). Files:
`src/app/mediaengine.cpp`, `src/qml/AudioBin.qml`.

**Confidence: medium.** Same single post.

---

## Covered without a finding to report
- **Run in the app:** Media Bin with a video and an image, trigger, transport, Media Inspector (image), media on
  slides, Audio Bin with a playlist, arrangement strip, timeline panel, Calendar window (empty), Clear Groups window,
  Looks window (one screen), Settings pages General, Import and Groups, Bible with the KJV sample (passage, long
  passage), presentation bundle and text export then import, playlist export then import into an empty workspace (both
  presentations found).
- **Read in code only:** arrangement menu and manager, calendar event editor (name, repeat, end, skip, test, actions),
  other Settings pages, Media Inspector video properties (in/out, markers, fades, rate, effects).
- **Not covered:** Screens configuration, a look that differs between several screens, running a calendar event,
  running a timeline, .pro6 and PowerPoint import.

## Side notes (not counted)
- Media Bin cues have no "Next" behaviour (go on to the playlist's next item, or a random one);
  `MediaPlaylists::playPlaylist` runs only one cue. The official pages that describe it
  (learn.renewedvision.com) could only be seen through search results.
- The same audio post mentions shuffle, filter and a transition length in the Audio Bin; the app has Random as an
  end behaviour but no filter and no audio transition control.
- The Bible KB (https://support.renewedvision.com/hc/en-us/articles/360041347594) lists "Break on New Verse" and
  Verse / Reference text box drop-downs; the app has "Verses per slide" and a theme picker instead.
