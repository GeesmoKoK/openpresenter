# Audit round 25: OpenPresenter vs ProPresenter

Runs: copy of the program, fresh copies of the demo workspace, offscreen (the 1280x720 pictures on an invisible Wayland
display), JavaScript through `--eval`, screenshots. The functions behind menus and controls were called; no clicks or keys
were sent.

## F1 (functional, high). An outline on one word spreads to all the text after it once the slide is saved
**ProPresenter.** Text formatting applies to the selected characters. No source looked up: a format that changes by itself
on saving is a fault in any case.
**OpenPresenter.** The RTF writer emits `\strokewidth` and `\strokec` for an outlined run and never emits `\strokewidth0`
for the runs after it (`src/core/rtf.cpp:470-473`). RTF keeps the value until it is changed. Highlight and character
spacing have this reset (`hlUsed`, `kernUsed`, `src/core/rtf.cpp:462-468`); the outline does not.
**Reproduce.** Edit mode, slide 1 of "Plain Song" ("One two three four / Five six seven eight"). Start typing in the box,
select "two", turn the text outline on, leave the box. Open the slide again (or restart and trigger it).
Observed, outlined characters:
- "two" before saving; "two three four Five six seven eight" after reopening.
- "One" before; the whole slide after.
The saved file has `\strokewidth-60\strokec2 two` and no later `\strokewidth`. On the live slide the lyrics after the word
are drawn with the black outline and look thinner and grey.
**Why it matters.** Lyrics change on screen after an operator emphasised one word, and the file keeps it. By reading the
writer only: a ProPresenter file with an outline on part of a text would lose its reset when that text is saved again.
**Fix.** Track `strokeUsed` as for highlight and write `\strokewidth0` for later runs without an outline.
**Test.** Outline one middle word, store, load: only that word has a text outline.
**Confidence: high** (run; the outline was applied by script to a selection).

## F2 (functional, medium). Next / Previous Background follows the playlist being looked at, not the one that is playing
**ProPresenter.** Next Background is Command+Right (Alt+Right on Windows), Renewed Vision, "Keyboard Shortcuts in
ProPresenter" (support.renewedvision.com, article 360042123293). That it steps through the *active* media playlist is
recorded in `docs/SPEC.md:315` as [KB]; the article search did not explain which playlist is meant, so this part has no
confirmed source.
**OpenPresenter.** `MediaPlaylists::step` works on `m_current`, the playlist selected in the bin
(`src/app/mediaplaylists.cpp:486`). If the live cue is not in it, it starts at that list's first or last cue
(`src/app/mediaplaylists.cpp:491-492`).
**Reproduce.** Playlist AAA (Shoreline, Firstlight, Curtain, Hills): trigger Shoreline. Create BBB, add Stone and Hills
(BBB is now selected; Shoreline is still on screen). Next Background.
Observed: **Stone**, from BBB, goes on screen. Expected: Firstlight.
**Also, same code.** Trigger Firstlight (2nd), remove it from the playlist (it stays on screen), Next Background:
Shoreline, the first cue, instead of Curtain. Trigger Curtain (2nd of Shoreline, Curtain, Hills), remove it, Previous
Background: Hills, the last, instead of Shoreline. No ProPresenter source for this case.
**Why it matters.** Browsing another playlist to prepare the next song is normal during a show; the next step then puts an
unprepared background on air.
**Fix.** Remember the playlist and position of the cue that went live and step from there.
**Test.** Trigger in one playlist, select another, Next Background: the second cue of the first.
**Confidence: high** for the behaviour (run); medium for ProPresenter.

## UI findings
None solid enough to report.

## Covered without a finding to report
Run:
- Partial bold, italic, size, colour, underline, strikethrough, capitals, highlight and superscript look the same after
  saving and reopening (compared as the editor's formatted text; only the outline differed).
- A bulleted list turned on for a text box is saved and drawn after reopening.
- 1280x720: Stage Editor, Edit mode and Bible mode (no translation installed) show no overlapping text; panels scroll.

Read only:
- Next / Previous with builds, also on the announcement layer (`src/app/appcontroller.cpp:760,782`,
  `src/app/screens.cpp:924-930`).
- Applying a theme with another number of text boxes (`src/core/themedoc.cpp`).
- Bible slides with two translations (`src/app/bible.cpp`).

## Side notes (not counted)
- With several objects selected the canvas shows no resize or rotation handles (`src/qml/EditorCanvas.qml`, handle
  `model`); read only, ProPresenter not checked.
- Not covered: builds compared on screen between stage and audience, multi-object editing run (group, distribute, order,
  locked), tables, two-translation Bible slides run, print/PDF layouts, search across libraries, mouse drags, and the
  other tool windows at 1280x720 (Screens, Looks, Masks, Props Editor, Settings, Calendar, Macros).

## Repairs
- F1: the writer ends an outline where it ends. Test: `anOutlineStaysOnItsWord`. Slides saved with the fault keep the wider
  outline; it has to be taken off by hand.
- F2: Next / Previous Background step in the playlist that holds the cue on air, whichever is in view, and go on from the place
  of a cue that was removed. Test: `backgroundsStepInThePlaylistOnAir`. No ProPresenter source confirms this choice.
