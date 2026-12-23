# Audit round 20: OpenPresenter vs ProPresenter

Runs: copy of the program, offscreen, fresh demo workspace, JavaScript through `--eval`, screenshots.
The functions behind menus and controls were called; no clicks or keys were sent.
Areas: transposing chords, Bible with two translations, arrangements after groups are emptied, macro editor.

## F1 (functional, medium). Transposing leaves "6/9" chords and chords in parentheses in the old key
**ProPresenter.** With a user key that differs from the original key the chords are transposed. No official article on the
rule found; a third-party editor's description says so (project "pro7chordeditorwin", search extract only). No source on
how ProPresenter itself treats these two spellings. Showing one chart in two keys is wrong in any case.
**OpenPresenter.** `chords::display` accepts only `root + text without "/" + optional /bass note`
(`src/core/chords.cpp:70`). Anything else is returned unchanged (`:73`): in `C6/9` the `/9` is not a bass note, and `(D)`
does not start with a note letter.
**Reproduce.** Amazing Grace, chords shown, original key G. Set the chords `G6`, `C6/9`, `(D)`, `D7sus4/A` at the start of
slides 1 to 4, then user key A. Observed on the slides: `A6`, **`C6/9`**, **`(D)`**, `E7sus4/B`. Every other chord on those
slides moved up (G to A, Em to F#m, G/B to A/C#). Expected: `D6/9` and `(E)`.
**Why it matters.** The band reads the chart from the stage screen and gets a few chords in the wrong key, with nothing to
tell them apart. Passing chords in parentheses and 6/9 chords are common. By code (not run), with Numbers or Numerals
notation the same chords stay as letters among the degrees.
**Fix.** Strip surrounding parentheses, transpose the inside and put them back; let the text after the root contain `/9`
(only a trailing `/A`-`/G` is a bass note).
**Test.** `display("C6/9", chords, "G", "A") == "D6/9"`, `display("(D)", ...) == "(E)"`.
**Confidence: high** (run, seen).

## U1 (behaviour, low). A group whose slides are all deleted stays in the song and in its arrangements
**ProPresenter.** No source found on what happens to such a group.
**OpenPresenter.** `SlideOps::deleteSlide` removes the slide's id from its group and never the empty group
(`src/app/slideops.cpp:179-187`). `LibraryOps::arrangementGroups` lists every group, with or without slides
(`src/app/importers.cpp:1659-1673`).
**Reproduce.** Amazing Grace, new arrangement "Sunday" from Master, delete slides 3 and 4 (all of Verse 2). The group list
of Master and of "Sunday" is still `Verse 1 | Verse 2 | Verse 3 | Ending`.
**Why it matters.** By code (the strip was not photographed), the arrangement strip and its palette still offer a
"Verse 2" that plays nothing, so the order shown is not the order sung.
**Fix.** Drop a group that has lost its last slide, also from the arrangements, in the same undo step. Only on deletion:
files may hold empty groups on purpose.
**Test.** After the steps above both lists are `Verse 1 | Verse 3 | Ending`.
**Confidence: high** for the data (run); medium that it should be changed.

## Covered without a finding to report
- Bible with two translations (five long verses): one verse per slide, both boxes and the reference fit, also on the
  preview. Five verses on one slide shrink to fit.
- Macro editor with one action of every listed type and a long name: nothing that matters seen.
- Read only: macros that start themselves are stopped, output window closing, message timer tokens, media in/out points.
- Not covered: find/replace (no such function seen in OpenPresenter, none confirmed for ProPresenter), workspace import,
  builds during a show (code only), slide notes, drag and drop (code only), props with timers, stage messages.

## Repairs
- F1: chords such as C6/9 and chords in parentheses change key with the others, in every notation. Test: in `test_core`.
- U1: a group goes with its last slide, also from the arrangements; Undo brings both back. Groups that were empty before stay, and so does the
  only group of a file. Test: `groupKeepsTheOrder`.
