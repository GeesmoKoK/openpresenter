# Audit round 41: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary
data. Where clicks and keys are named they were synthesized; the rest was done by calling functions.

## F1 (functional, medium). In the Props Editor, renaming or deleting a prop empties Undo, and a deleted prop cannot be brought back
**ProPresenter.** Undo is Ctrl+Z / Cmd+Z (support article 360042123293, "Keyboard Shortcuts in ProPresenter"; read as a search
summary). No source states that it restores a deleted prop, or what a rename does to the undo history.
**OpenPresenter.** Every change to the list of props (`Props::changed`, `src/app/props.cpp:65`) builds the edited document again
(`rebuild`, `adopt` at line 50). The editor's undo sees a scratch document that was replaced and drops all its steps
(`src/app/editorops.cpp:519`). Delete (`src/qml/PropsEditor.qml:49`) asks nothing.
**Reproduce.** Props "Bravo" and "Charlie", editor open on Bravo. Add a rectangle. Type "Lower" in the Name field, Return. Press
Ctrl+Z. Then click "Delete" and press Ctrl+Z.
**Observed.** Before the rename Undo is enabled. After it Undo is disabled and Ctrl+Z leaves the rectangle (2 objects). "Delete"
removes the prop; Ctrl+Z does nothing and only "Charlie" is left. Control: add the rectangle and press Ctrl+Z without renaming:
it is removed (2 objects -> 1).
**Why it matters.** One wrong click on "Delete" loses a designed lower third for good, and naming a prop makes the drawing done
before it permanent.
**Fix.** Keep the list changes as undo steps of the Props Editor (snapshot of the props document), or at least ask before Delete
and keep the slide history when only a name or an option changes.
**Test.** After the rename Ctrl+Z still removes the rectangle; after Delete it brings the prop back.
**Confidence: high** (run; typing, Return, "Delete" and Ctrl+Z synthesized, the rectangle added by calling `EditorOps.insert`).
That New Prop, Duplicate and Auto Clear empty the history the same way is read, not run.

## U1 (behaviour, low). The copy of a Look does not say what it is a copy of
**ProPresenter.** No source for the name it gives a duplicated Look.
**OpenPresenter.** Duplicate passes an empty name (`src/qml/LooksWindow.qml:32`) and gets "Look N" (`src/app/screens.cpp:625`).
Props and macros call their copies "... Copy".
**Reproduce.** Looks window, right-click "LookA" > Duplicate.
**Observed.** The list reads "Default, LookA, LookB, Look 4". By a call, the copy of "Worship" is "Look 3". The copy has the same
layer settings, so the list gives no way to tell where it came from.
**Fix.** When `copyFrom` is set and no name is given, use the source's name plus "Copy".
**Test.** Duplicating "Worship" gives "Worship Copy".
**Confidence: high** that it happens (run, menu clicked); low importance.

## Covered without a finding to report
Run:
- Stage Editor: text typed in "Content", then another object clicked, another layout clicked, "Show", or the window closed with
  the cursor in the field: saved to the right object each time; Ctrl+Z takes it back.
- Configure Clear Groups: name typed, another group clicked, and "Done": saved to the right group. Macro editor: name typed, window
  closed: saved.
- Messages: text token typed, then "Show" or another message clicked: saved. Timers: duration typed, "Start" clicked: the new time runs.
- Looks: a look duplicated, the copy's name typed, another look deleted by menu: the name goes to the copy.
- Quick Edit: a slide before the edited one deleted while typing: the text goes to the right slide.
- Library filter: letters, Space and digits typed in it trigger nothing; after a click on a slide, or on a song in the filtered
  list, the group hot key, PgDown and Space work. (Return and Escape do not leave the field; no source for what they should do.)
- Builds: two builds stepped with Right, their order swapped and a third added while live: what was shown stays, the new one
  comes with the next Right.
- Reflow on a song in a playlist with an arrangement (verse 2, verse 1, verse 2): the live slide split and undone; the live slide
  joined into the one before it, then Show mode, Right, Right, Space: the show goes on with the next slide of the arrangement.
  PgDown does nothing while Reflow is in front (no source for what a clicker should do there).
- Announcements looping by Go to Next while a song is live, a timeline on each layer playing: Right moves the song only; Clear
  Slide and clearing the announcements each leave the other layer alone (the running timelines bring their slides back at their
  cue).

Not run: Screens window, Calendar, theme editor and mask editor in this round's sense (change from their list, undo, edit);
lyrics import over an existing song (the one try failed in the probe itself and proved nothing).

## Repairs
- F1: the drawn document is only built again when props were added or deleted, so a new name or a change of collections leaves the
  undo steps. Delete asks first, in the editor and in the Props panel; it still cannot be undone, and New Prop, Duplicate and
  Delete still empty the undo history. Test: `propsEditorKeepsEachPropsSlide` (the panel's question was not run).
- U1: the copy of a Look is named "<Look> Copy". Test: `screensRoundTrip`.
