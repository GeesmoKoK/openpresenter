# Audit round 33: OpenPresenter vs ProPresenter

Runs: build of the last commit, throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary data,
two made-up Bibles (JSON). Editor, Bible field and slide clicks and keys were synthesized; imports, exports, macro set-up and
some editor values were driven by calling functions. ProPresenter's behaviour: web search only; where nothing was found it says so.

## F1 (functional, high). A verse of a one-chapter book typed the usual way ("Jude 5") is not found
**ProPresenter.** No source found on one-chapter books (Renewed Vision, "Using Bibles in ProPresenter",
support.renewedvision.com/hc/en-us/articles/360041347594, describes typing a passage).
**OpenPresenter.** `parse` reads the single number after a book name always as a chapter (`src/app/bible.cpp:90`; the pattern
allows no special case for Obadiah, Philemon, 2 John, 3 John, Jude). Chapter 5 does not exist, so `Bibles::show` refuses
(`:668`) and the view treats the text as a keyword search (`src/qml/BibleView.qml:21-22`).
**Reproduce.** With John 3:16-18 shown, type `Jude 5` in the passage field, press Return. Then `Jude 3-4`.
**Observed.** The field reads `Jude 5`, the three slides still are John 3:16-18, no message. The same for `Jude 3-4` (read as
chapters 3 to 4). `Jude 1:5` works.
**Why it matters.** It is how these books are cited. The operator waits for the verse and finds the previous passage.
**Fix.** For a book with one chapter and no `:`, read the number (and range) as verses.
**Test.** `Jude 5` and `Jude 1:5` give the same reference; `Jude 3-4` gives verses 3 and 4.
**Confidence: high** (run with real clicks and keys; the other four books by the code).

## F2 (functional, high). Importing a lyrics text moves the lines before the first section header to the end of the song
**ProPresenter.** No source looked up. An import that changes the order of the text is a fault in any case.
**OpenPresenter.** Slides before the first header belong to no group (`src/app/importers.cpp:395`), and slides without a
group are listed after all groups (`src/core/prodoc.cpp:155-160`). A `[]` header, which the program's own text export writes
for slides without a group, is dropped on import (`importers.cpp:497`), so those slides join the group before.
**Reproduce and observed.**
- Import a `.txt` reading `Welcome` / blank / `[Verse 1]` / `alpha` / blank / `[Chorus]` / `beta`. Slides: `alpha` (Verse 1),
  `beta` (Chorus), `Welcome` (no group). Clicking the first slide puts `alpha` on air.
- Export "Holy Holy Holy" (fixture) as text and import it: its last two slides had no group and come back as Verse 2.
- "v7 - Feature Test": the ungrouped slides stood before "Tag" and come back after it (export and import).
**Why it matters.** A title or opening line at the top of a text file ends up as the last slide of the song.
**Fix.** Keep groupless slides where they stand (give leading ones a group of their own, or put them in a nameless group at
that place), and keep the `[]` header on the way through `fromSongText`.
**Test.** The three cases above: the order and the groups of the slides are those of the text.
**Confidence: high** (run).

## F3 (functional, medium). Common Spanish book titles are not understood
**ProPresenter.** No source found.
**OpenPresenter.** The table holds one Spanish name per book and a few short forms (`src/app/bible.cpp:34-42`, `bookIndex`
`:64`); the book pattern allows only a digit before the name (`:82`).
**Reproduce and observed** (`parse` called): `Hechos de los Apóstoles 2`, `Cantar de los Cantares 2`, `San Juan 3:16`,
`S. Juan 3:16`, `1a Corintios 13`, `I Corintios 13` are all refused. `Hechos 2`, `Cantares 2`, `Juan 3:16`, `1 Co 13` work.
**Why it matters.** These are the titles printed in Spanish Bibles; in the view the failure is silent (U1).
**Fix.** Add the long titles as names, strip a leading `San`/`S.`, accept `1a`, `1ª`, `I`, `II`, `III`.
**Test.** The six references above resolve.
**Confidence: high** for the parser (run), the view's reaction by the code and U1.

## U1 (behaviour, medium). A reference that cannot be shown says nothing and leaves the previous passage on screen
**ProPresenter.** No source found.
**OpenPresenter.** A refused reference falls back to the word search (`src/qml/BibleView.qml:19-23`); with no hit the list is
empty, so the grid stays, with the old slides and the old reference, under the newly typed text.
**Reproduce and observed.** After `Jude 1:5`, type `John 3:99` (the chapter has 36 verses), Return; then `Juan 3:16b`. Both
times the field shows what was typed and the slide below still is Jude 1:5.
**Why it matters.** A quick click on the tile puts the wrong passage on air.
**Fix.** Say "Passage not found" (and grey or empty the grid) when neither a reference nor a search gave a result.
**Test.** Each of the two inputs shows the message; a valid reference removes it.
**Confidence: high** (run).

## U2 (behaviour, medium). Size typed while editing text: the keyboard stays in the number box and Escape is dead
**ProPresenter.** No source found.
**OpenPresenter.** A number field commits on Return and keeps the focus (`src/qml/EditorInspector.qml:107`). Escape ends text
editing only from the text itself (`src/qml/EditorCanvas.qml:395`), and the editor's own Escape is off while typing
(`src/qml/EditorView.qml:97`, `:108`).
**Reproduce.** Insert a text box, Return, type, select a word with Shift+Left, click Size, type `100`, Return. Type `x`, press
Escape.
**Observed.** The word is 100 pt. `x` does not reach the text, the focus is still the inspector's field, and after Escape the
text box is still being edited.
**Why it matters.** The next words the operator types go into the Size box instead of the slide.
**Fix.** After a commit from the inspector during text editing, give the focus back to the canvas text.
**Test.** The steps above: `x` replaces the selected word, Escape ends the editing.
**Confidence: high** (run). Other inspector fields have the same code (read).

## Covered without a finding to report
Run:
- Editor: insert text box (audience preview changed), typing, Ctrl+B and Ctrl+= on a selection, font size on a selection;
  insert shape, nudge with arrows and Shift+arrows and undo, copy/paste on the same and on another slide, duplicate, undo.
- Bible: look up, two verses per slide and save as presentation, two translations saved to a playlist, verse on air while
  another passage is looked up (stays on air), Right after the last verse (stays).
- Macros: one macro with Look, stage layout and Clear Slide by hot key, and as a slide action.
- Import/export: playlist with two songs of the same name from two libraries, imported in an empty workspace (both right);
  text round trip of all fixtures; bundle of a presentation whose picture is gone (reported as missing, imports).
- Network API on localhost: the three existing API tests (password, wrong password, commands, bad requests); a removed
  presentation by id and in a playlist (404), next, previous, clear, unknown message (404).

Not run: editor mouse resize (Shift/Alt), rotate, align, distribute, layer order, lock, bullets, line spacing, font choice;
Bible next/previous chapter and theme; macro at startup; a Look that hides a layer followed by another Look; Clear Groups;
timers through the API in an own run; the remote web page itself.

## Side notes (not counted)
- Pasting one copied object twice on a slide puts both copies at the same place (offset is only against the original), so the
  second is hidden under the first (run).
- Lyrics export writes only the first text box of a slide (run on "v7 - Feature Test"; related to the known Reflow limit).

## Repairs
- F1: a number after the name of a book with one chapter is a verse ("Jude 5", "Jude 3-4"); "Jude 1" is still the chapter.
- F2: slides without a group that stand before or between groups get a nameless group at that place, and `[]` ends a group on the
  way in as it does on the way out. Test: `songTextFiles`.
- F3: the long Spanish and English titles, San / S. before the name, and 1a, 1ª, 1st, I, II, III. Test: `bibleReferences`.
- U1: the Bible view says what was not found and which passage the slides still show. The old slides are kept on purpose: the
  passage may be on air. Test: `bibleLookupIsNotLive`.
- U2: Return in a number or in the font name goes back to the text that is being edited; Escape too, without the change. Test:
  `editTextOnTheCanvas` (Size).
- Side notes are left as they are.
