# Audit round 36: OpenPresenter vs ProPresenter

Runs: build of the last commit, throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary data,
silent pictures only. Clicks, keys and drops named below were synthesized; set-up was done by calling functions.

## F1 (functional, medium). A change of "Clear" on a message that is on air is not honoured
**ProPresenter.** The Dismiss setting of a message controls when it leaves the screen (Renewed Vision support article 360050786794,
read through a summarising fetch). It does not say what a change on a message already showing does.
**OpenPresenter.** The removal timer is armed only in `Messages::show` (`src/app/messages.cpp:410-412`); `setClearType` (`:311`) and
`setTimeToRemove` (`:316`) only store the value.
**Reproduce.** Message with Clear "After Time", 3 s. Show. After 1 s choose "Manually" in the Clear box. Wait.
The reverse: Clear "Manually", Show, choose "After Time" (3 s), wait.
**Observed.** First: the box reads Manually, the message is still gone 3.5 s after Show. Second: still on air 4 s later.
**Why it matters.** "Leave that parent call up" is not obeyed: the notice vanishes while the panel says it is cleared by hand.
**Fix.** On a change of clear type or time, cancel the pending timer (a new generation) and arm again if the message is active.
**Test.** The two sequences above.
**Confidence: high** for the behaviour (run, both directions, type chosen in the combo box by click and keys). A change of the
seconds alone follows from the same code (read, not run).

## F2 (functional, low-medium). A media playlist cannot be put into a playlist folder
**ProPresenter.** `docs/SPEC.md` 1.8 lists playlist folders in the Media Bin ([KB]). That playlists are dragged into folders comes
only from a search summary of ProPresenter 6 documentation; no ProPresenter 7 page was found, so this is weakly sourced.
**OpenPresenter.** The outline rows have no drag, a folder row accepts nothing (`src/qml/MediaBin.qml:131-133`), and the menu of a
playlist has no "Move to" (`:382-389`); `MediaPlaylists` only moves cues (`src/app/mediaplaylists.h:49`). The Library's playlists
do have "Move to" and drag.
**Reproduce.** + > New Playlist Folder "Christmas", a playlist "Loops". Drag "Loops" onto "Christmas"; right-click "Loops".
**Observed.** Both stay at top level. The menu is `Rename…`, `New Playlist in Folder` (disabled), `Delete`.
**Why it matters.** A folder can only hold playlists created inside it afterwards; the existing ones cannot be sorted into it
(their cues would have to be moved one playlist at a time, and a smart playlist cannot be rebuilt that way).
**Fix.** "Move to" (folders and top level) in the playlist menu, or drag as in the Library.
**Test.** After the move the playlist is listed under the folder and survives a reload.
**Confidence: high** for the behaviour (run), **low-medium** for ProPresenter.

## U1 (behaviour, low-medium). Duplicate inside a prop or macro collection seems to do nothing
**ProPresenter.** No source looked up. A command with no visible result is a fault in any case.
**OpenPresenter.** `add` puts the new entry into the collection in view, `duplicate` does not (`src/app/props.cpp:168`; `src/app/macros.cpp:122`).
**Reproduce.** Props tab, collection "Sunday" with one prop. Right-click its tile > Duplicate. Same with a macro in a macro collection.
**Observed.** The collection still lists one entry; "Lower third Copy" / "Walk in Copy" exist only under "All".
**Why it matters.** The operator duplicates again and again, and the copies pile up unseen.
**Fix.** Add the copy to the current collection (after the original).
**Test.** The steps above: two entries in the collection.
**Confidence: high** (run, menu clicked).

## Covered without a finding to report
Run:
- Messages: countdown token ending with "after timers" (leaves, also shown again); value typed into a text token while another
  message times out (kept); name and delay typed in the macro editor, then another action row clicked (saved to the right action).
- Removing another prop or message while one with a 2 s transition is on air (the preview's lit pixels unchanged).
- Stage: current/next text, notes, group names and slide count through live, Clear Slide (F2 key) and last slide.
- Themes (popover clicked): two text boxes on all slides of a song on air, back to one box, Ctrl+Z twice; "This Slide" with the
  lower third, Right, Ctrl+Z. All as expected.
- Media: cue dropped on a slide, slide clicked; its file taken away, slide clicked again (no picture, the slide still goes live);
  scaling changed while the cue is on air (followed at once).

- Stage layout chosen by clicking its tile, and changed by a stage layout action.
- Macro run by click and from a slide, with a 1 s delay on one action (ran after the delay).
- Library playlist folders (functions, not the menu): two levels, a playlist in, out again, a folder refused into its own child,
  rename of a nested folder.

Not run: editing a stage layout while shown, stage timer colours near the end, chord chart, theme editor, video loop/stop/next,
media filter and cue rename, macro hot key and the order of its actions, single-prop collections, editing a prop or message text
on air (round 35 covered the prop).

## Repairs
- F1: a new "Clear" setting or time counts from the moment of the change for a message on air; the earlier timer does nothing.
- F2: Move to in the menu of a media playlist (folders and top level). No drag. The menu itself has no test.
- U1: a copy of a prop or macro goes into the collection in view, at its end.
- Tests of all three: `test_controls`.
