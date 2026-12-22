# Audit round 03: OpenPresenter vs ProPresenter

Date: 2026-12-22. Binary: `build/openpresenter` as it was, not rebuilt. Fixtures: `tests/fixtures/pro7/*.pro`.
Screenshots, scripts and the runner are in `/tmp/claude-1000/s/368714180874/scratchpad/audit3/` (called `audit3/` below).
Runs used `QT_QPA_PLATFORM=offscreen`, `--screenshot`, and their own root, `XDG_CONFIG_HOME` and `XDG_DATA_HOME`.

```
run.sh <name> "<js>" --open "$PWD/root/Libraries/Default/Amazing Grace.pro" [...]     # writes <name>.png
```

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Macros, props, timers, messages and stage layouts cannot be dragged from Show Controls onto a slide | functional | high |
| F2 | Media cannot be dropped into a presentation as its own slide (bin or file manager) | functional | medium |
| F3 | Props, Messages and Bible have no transitions button: no transition type can be chosen | functional | high |
| U1 | The slide menu has no Add Action, Edit Action or Remove Action submenus | UI | high |
| U2 | Stage Editor text has only size, seven colours and left/center/right | UI | high |
| U3 | A macro's icon on a slide does not take the macro's colour | UI (small) | medium |

---

## F1. Show Controls items cannot be dragged onto a slide

**ProPresenter.**
- "Using Macros in ProPresenter" (https://support.renewedvision.com/hc/en-us/articles/4402663090323): "You can also
  drag the Macro from show controls onto the slide."
- "Volunteer Operator's Guide", video transcript
  (https://renewedvision.com/blog/volunteer-operators-guide-to-propresenter-7): "So if I drag this one on, you'll see
  that the M is this different color".
- The sources name Macros. The same gesture for props, timers, messages and layouts is SPEC's reading (line 1182,
  "drag of the object itself"), not checked here.

**OpenPresenter.** `MacrosPanel.qml`, `PropsPanel.qml`, `TimersPanel.qml`, `MessagesPanel.qml` and `StageControls.qml`
have no `Drag`. The slide tile only accepts media, video input and Action Palette drops
(`src/qml/SlideSection.qml:189-197`).

**Reproduce.** `run.sh drag "$(cat drag.js)" --demo-controls --show-tab macros` presses on the first macro, moves to
slide 1 and releases. Log: `before []`, `after macro drag []`. `pdrag.js` with `--show-tab props`:
`after prop drag []`. Screenshot: `drag.png` (its menu shows the control right-click; ignore it).

**Expected fix.** Give the tiles of those five panels a `Drag` with a mime type carrying the action type and the target
uuid; the slide `DropArea` adds the action with that target (`Actions`), without opening the Slide Actions window.
A plain click must still trigger. Table rows must accept the same drops.

**Confidence: high.** Two official statements for macros, SPEC line 1124.

## F2. Media cannot be dropped into a presentation as its own slide

**ProPresenter.** KB "What's the difference between Backgrounds and Foregrounds"
(https://support.renewedvision.com/hc/en-us/articles/360011694154, **seen only through search results**; the page
redirects to a login): a file dropped on an existing slide becomes a Background; dropped between slides, or alone in a
presentation, it becomes a Foreground. SPEC line 227: "Media-only cues (media dragged between slides) [KB]".

**OpenPresenter.** The only `DropArea` of the slide view is inside each slide tile (`src/qml/SlideSection.qml:189`).
The space after or between slides accepts nothing, and the tile rejects file-manager URLs (`:195`, `d.accepted =
false`). `grep hasUrls src/qml` finds drops only in the audio bin, media bin and playlist/library panel.

**Reproduce.** `run.sh drop "$(cat drop.js)"` lists the live drop areas. In the slide view they are exactly the seven
tiles (x 251-1237, y 136-454); the empty area below (y 455-650) has none. Screenshot: `drop.png`.

The only way now is: New Slide, then drag a cue from the bin onto the blank slide. A file from the desktop must first
be imported into the bin.

**Expected fix.** A drop between tiles (with an insertion line) or on the empty area creates a media cue there, as
Foreground, from a bin cue or from image/video URLs; one undo step. A file URL dropped on a tile becomes its
Background. Files: `src/qml/SlideSection.qml`, `src/app/mediaplaylists.cpp`.

**Confidence: medium.** The source is official but old and was not opened.

## F3. Props, Messages and Bible offer no transition choice

**ProPresenter.** KB "Guide to Using Transitions"
(https://support.renewedvision.com/hc/en-us/articles/360041342354): "There is a transitions button that will open the
Advanced Transitions menu" "in the following locations: Props, Bibles, and Messages." These "will not follow your
global transitions, so they must be set in the respective windows."

**OpenPresenter.** Props has a seconds spinner only (`src/qml/PropsPanel.qml:44-50`); `PropsLayer.qml:18` animates
opacity only. Messages has a seconds spinner only (`src/qml/MessagesPanel.qml:159-165`). The Bible view has no
transition control at all (`grep -i transition src/qml/BibleView.qml src/app/bible.cpp` finds nothing; its Options
popup has slide options only). The app already has the Advanced Transitions window (`TransitionWindow.qml`, used by
the media inspector as `which: "custom"`).

**Reproduce.** `run.sh props "" --demo-controls --show-tab props`; `run.sh msgedit '<click Edit>' --demo-controls
--show-tab messages`; `run.sh bible "" --mode bible`. Screenshots: `props.png` ("0.5s"), `msgedit.png`
("Transition 0.5s"), `bible.png`.

**Expected fix.** A transition button in the three places that opens `TransitionWindow`; store the whole
`rv.data.Transition` (not only its duration) for props and messages, and a separate one for Bible slides; the layers
play that effect.

**Confidence: high.** Search results also mention a per-prop transition in the Props Editor; that was not confirmed on
a page and is not part of this finding.

---

## U1. The slide menu has no Add / Edit / Remove Action submenus

**ProPresenter.**
- https://support.renewedvision.com/hc/en-us/articles/1500000020301 : "Right-click on any slide, select Add Action,
  select Communication, select MIDI, and select MIDI Note On." and "right-click the slide and choose Remove Action".
- https://support.renewedvision.com/hc/en-us/articles/1500000025242 : "You can edit or remove any action by
  right-clicking on the slide with an action assigned to it."
- The Macros KB (above): Add Action ▸ Add Macro.

**OpenPresenter.** The slide menu (`src/qml/SlideGrid.qml:197-255`) has one item, "Actions & Go to Next Timer…"
(`:251`), which opens a separate window (`ActionsSlideWindow.qml`). To add a stage layout or a timer: menu, window,
"Add Action ▾", pick, choose the target in a form, Done. SPEC line 236 asks for the submenus.

**Reproduce.** `run.sh ctx '<right-click slide 1>'`; screenshot `ctx.png`.

**Expected fix.** "Add Action ▸" grouped by the categories of `Actions::actionTypes()`, with a last level listing the
targets (which macro, prop, timer, layout, look, message), so one path adds a complete action. "Edit Action ▸" and
"Remove Action ▸" list the slide's actions, plus Remove All; they apply to the selection. Keep the window for
Go to Next. The same menu serves Table view.

**Confidence: high.**

## U2. Stage Editor text formatting is a fraction of ProPresenter's

**ProPresenter.** KB "Stage layouts" (https://support.renewedvision.com/hc/en-us/articles/360041407794): for an object
with text "you will have a shape and text tab appear on the right side of the editor", and the Text tab "looks
identical to the text tab in the Edit Mode of presentations."

**OpenPresenter.** The inspector has Name, Position, Size, Font Size, seven colour swatches, Left/Center/Right and five
fill swatches (`src/qml/StageEditor.qml:179-203`). There is no font family, bold/italic, free colour, vertical
alignment, stroke, shadow or text scaling, all of which the app's own Edit inspector has (`editsel.png`). So stage text
cannot be made to match a church's font or be outlined over video.

**Reproduce.** `run.sh stageed "" --open-window stageEditor --shot-window Stage`; screenshot `stageed.png`.

**Expected fix.** Shape and Text tabs for stage objects, reusing the `EditorInspector.qml` sections; store the values
in the layout element's text attributes so they round-trip, and draw them in `StageDisplay.qml`. Files:
`src/qml/StageEditor.qml`, `src/app/stage.cpp`.

**Confidence: high.**

## U3. A macro's icon on a slide does not take the macro's colour

**ProPresenter.** "Volunteer Operator's Guide" (URL in F1): "you'll see that the M is this different color because that
macro is a different color."

**OpenPresenter.** Every action icon is drawn in the label bar's black or white (`src/qml/SlideTile.qml:88`,
`barRect.ink`). The model passes only the action types (`src/app/slidesmodel.cpp:95-97`), so colour and icon of the
macro are lost, and two different macros look identical.

**Reproduce.** `run.sh mac "$(cat mac.js)" --demo-controls --show-tab macros` colours two macros red and green and puts
them on slides 1 and 2. `mac.png`: the macro tiles are red and green, the two slide icons are the same white M. (The
script writes to the fixture copy; `ag.bak` restores it.)

**Expected fix.** Pass the target's colour and icon for macro actions, draw that `MacrosGlyph` in the macro's colour on
a contrasting backing, one per macro; refresh when the macro changes. Files: `src/app/slidesmodel.cpp`,
`src/qml/SlideTile.qml`.

**Confidence: medium.** One official video line. A small change.

---

## Covered without a finding to report
- **Run in the app:** Show Controls Props and Macros panels, Props Editor, Messages editor, Edit mode with nothing and
  with a text object selected, Stage Editor, Bible view with no translation, Calendar window with one event, Settings
  (General page; tab list), slide menu, empty media bin.
- **Read in code only:** Macro editor, Configure Clear Groups (all eight elements of the Clear Groups KB, icon, tint,
  timeline gear are there; only "your own icon" is missing), clear button order (matches the interface KB), Media
  Inspector (every Properties item of the KB is there; markers sit inside Properties rather than in their own tab),
  import/export dialogs and menus, media bin and library menus, calendar actions.
- **Not covered:** real media in the bin and inspector, import/export round trips, arrangement strip and manager
  (not re-run), Bible with a translation installed, the other Settings pages in the running app.

## Side notes (not counted)
- Slides cannot be dragged to a new position in the slide view (`SlideSection.qml` has no tile drag). No official text
  was found; the operator video even advises using arrangements instead. SPEC should settle it.
- Stage layout thumbnails with no live content are black, so "Current/Next" and "Lyrics Only" look the same
  (`bible.png`). No source compared.
- The Macros ▸ Color submenu lists hex codes as item names (`MacrosPanel.qml`, `palette`).
