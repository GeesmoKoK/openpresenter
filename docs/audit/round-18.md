# Audit round 18: OpenPresenter vs ProPresenter

Runs: copy of the program, offscreen, fresh demo workspace, JavaScript through `--eval`, screenshots of the result.
The functions behind menus and controls were called; no clicks or keys were sent.
Areas: Audio Bin, media inspector, Masks, Key Mappings, stage editor, timeline at 1280x720, network API, two instances.

## F1 (functional, high). The Masks window does not show the selected mask's shape, and Size or Preset replaces it
**ProPresenter.** No source. Replacing a drawn mask without being asked is a fault by itself.
**OpenPresenter.** Preset and Size belong to the window, not to the mask (`src/qml/ScreensMasksWindow.qml:13-15`,
`:52-53`): they stay at "Frame" and 0.1, or at whatever was last used, whichever mask is selected. Moving Size applies
that preset to the selected mask. `Screens::setMaskPreset` first removes all its shapes (`src/app/screens.cpp:789`),
including those drawn with Edit Shapes. The change is saved at once; the window has no undo.
**Reproduce.** `Screens.addMask('Balcony rail','letterbox',0.2)`, open Masks: the picture shows the letterbox, Preset
reads "Frame", Size stands at 0.1. Touch Size: the mask becomes a frame (top, bottom, left and right bars).
**Why it matters.** A mask fitted to the room's screen is lost by nudging a slider to "make it a bit bigger".
**Fix.** Keep preset and size with the mask (or read them from its shapes), show "Custom" for drawn shapes, and disable
Size for it or ask before replacing.
**Test.** Select a letterbox mask: Preset reads Letterbox. Edit its shapes: Size does not remove them.
**Confidence: high** for what the window shows (run, seen). The slider was not dragged; its effect is read from the
handler and `setMaskPreset`.

## F2 (functional, medium). Adding a track to an audio playlist rewrites the playback setting of every track
**ProPresenter.** Playback behaviour is set per track, in the Inspector (Renewed Vision, "Working With Audio in
ProPresenter 7", https://renewedvision.com/blog/?p=214345; search extract only). That adding a file leaves the other
tracks alone has no source.
**OpenPresenter.** `addFiles` reads the list's behaviour and, unless it is Stop, applies it to all tracks
(`src/app/audiobin.cpp:228`, `:253`). `setBehavior` overwrites each track's playback (`:185`). The list's "Loop Track"
is read from the first track only (`:160`).
**Reproduce.** (a) Playlist with a, b. Set a to Loop (track menu or inspector). Add c. Before: a loop, b stop.
After: a, b, c all loop. (b) Playlist with a, b set to "Next". Set b to Loop for Count 3. Add d. Before: b count 3.
After: a, b, d all stop.
**Why it matters.** A pad that should loop or a cue set to play three times changes without a word when a song is added
during preparation. In (a) every track now loops, so the list never moves on.
**Fix.** Give only the added tracks the list's behaviour; do not call `setBehavior` on the whole list.
**Test.** Both cases: tracks that were already there keep their playback and count.
**Confidence: high** (run).

## U1 (behaviour, low). Key Mappings reports conflicts on a fresh installation
**ProPresenter.** No source.
**OpenPresenter.** A shortcut used twice is marked even when the two commands are never enabled at the same time
(`src/qml/KeyMappingsWindow.qml:27-29`; `src/qml/MainMenu.qml:102`, `:154`, `:192`, `:209`).
**Reproduce.** Open Key Mappings on a new workspace and press Conflicts: six rows in yellow (Ctrl+Alt+C: Copy Text
Style / Calendar; Ctrl+Alt+B: Bible / Send Backward; Ctrl+0: Stage Screens Only / Fit Slide). Each pair is split between
Edit mode and the other modes.
**Why it matters.** The operator cannot tell a real clash of their own from these, and may change keys that work.
**Fix.** Do not count a pair when one command is Editor/edit-only and the other is disabled in Edit mode.
**Test.** New workspace: the Conflicts list is empty.
**Confidence: high** (run, seen). That the pairs never clash is read from the `enabled` conditions.

## U2 (behaviour, low). At 1280x720 the timeline leaves only a clipped strip of slides
**ProPresenter.** No source.
**OpenPresenter.** The timeline panel has a fixed height of 190 (`src/qml/SlideGrid.qml:156`) and cannot be resized.
**Reproduce.** Window 1280x720, Media bin open, Amazing Grace, open Timeline: about 70 pixels of slides remain. The
thumbnails are cut at the bottom and their group and number strips are not visible.
**Why it matters.** While recording, the operator cannot see which slide or group they are about to click.
**Fix.** A split bar between slides and timeline, or a smaller panel when the window is low.
**Test.** At 1280x720 with the timeline open, one whole row of slides with its label is visible.
**Confidence: high** (run, seen). Closing the Media bin gives the room back (not run).

## Covered without a finding to report
- Network API on localhost: status, layers, clear slide, slide index and next after a clear answered consistently. The web page was only read.
- Two instances on one workspace: a playlist and a slide text made in each survived, after a restart too. Only this sequence was run.
- Stage editor and audio media inspector: nothing cut that matters (seen).
- Not covered: Find/replace (none found here, and no source that ProPresenter's behaviour differs), workspace export, builds, chords, Bible with two translations, notes, drag and drop.

## Repairs
- F1: Preset and Size show what the selected mask is made of; a mask drawn by hand reads "Custom" and its Size is off. Choosing a preset still
  replaces the shapes, without a question. Test: `maskPresetIsRead`; the window was seen with a letterbox.
- F2: only the added tracks take the behaviour of the list. Test: `addedTracksLeaveTheOthers`.
- U1: commands of Edit mode and of the other modes no longer count as a conflict with each other. Test: `noKeyConflictsAtFirst`.
- U2: a bar between slides and timeline; the timeline starts lower when there is little room. At 1280x720 one row of slides is seen, its labels
  only after moving the bar (seen in a picture, no test).
