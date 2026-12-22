# Audit round 07: OpenPresenter vs ProPresenter

Date: 2026-12-22. Binary: a copy of the program as it was (`r7/openpresenter`), not rebuilt. Fixtures:
`tests/fixtures/pro7/*.pro`, `tests/fixtures/bible/kjv-sample.json`. Runs used `QT_QPA_PLATFORM=offscreen`,
`--screenshot`, `--eval`, and their own root and XDG folders (`r7/run.sh <name> "<js>"`, `ROOTN=<root>`).

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Editing slides during a show loses the live position: deleting an earlier slide changes what is on screen | functional | high |
| F2 | Bible: entering another passage puts it on screen at once | functional | medium-high |
| F3 | Stage "Playlist Item" names follow the clicked item, not the live one | functional | medium-high |
| U1 | Stage linked objects have no source options (Slide Count is always "3 / 7") | UI | high |
| U2 | Key Mappings cannot give a key to a Look or a stage layout | UI | medium |

---

## F1. Editing during a show moves the live position

**ProPresenter.** The live slide is a particular slide, and Next goes to the one after it. Arrangements can be edited
for a song in use (https://support.renewedvision.com/hc/en-us/articles/360041809973, opened: how to set and change
arrangements). No page was found that describes editing while live: this side is inferred.

**OpenPresenter.** The live slide is kept as two numbers, a cue index `m_liveCue` and a position in play order
`m_liveRow` (`src/app/appcontroller.cpp:626-628`). A change to the live document only re-emits `liveChanged`
(`:39`). `SlideOps::deleteSlide` removes the cue from the array (`src/app/slideops.cpp:186`), so later indexes shift.
`LibraryOps::setArrangementGroups` (`src/app/importers.cpp:1586`) does not recompute `m_liveRow`. Only switching a
playlist item's arrangement does (`appcontroller.cpp:497-501`).

**Reproduce** (Amazing Grace, slide 3 live, "Twas grace..."):
- `SlideOps.deleteSlide(path, <cue of slide 1>)`: with no click, the live text becomes "How precious..." (the next
  slide). Run `del2`; `del.png` shows the audience preview after one more Next.
- `SlideOps.duplicateSlide(path, <cue of slide 1>)`: "next" (also on the stage) is now the slide already on screen;
  Next shows the same words again. Run `dup`.
- With an arrangement live, `LibraryOps.setArrangementGroups` adding "Ending" at the start: same effect. Run `arr2`
  (`arr.js`).

Not run, same code path: Reflow merge (it removes a cue), delete in the editor navigator, undo.

**Why it matters.** Removing a spare slide or adding a chorus to the arrangement during a song is normal. The room sees
the wrong words, or the clicker seems dead.

**Fix.** Remember the live cue's UUID and which occurrence of it is live. On every change of the live document or its
arrangement, find `m_liveCue` and `m_liveRow` again. If the live slide itself was deleted, keep its picture until the
next trigger (or clear it), and make Next go to the slide that followed it. The same for the announcement cue
(`Screens::announcementCue`, not tested). **Test.** e2e: slide 3 live; delete slide 1 and assert `liveText` is unchanged
and Next gives the old slide 4; repeat with a duplicate and with an arrangement edit.

## F2. A new Bible passage goes straight to the screen

**ProPresenter.** "Using Bibles and Multi-Translation Scripture in ProPresenter 7"
(https://www.renewedvision.com/blog/using-bibles-and-multi-translation-scripture-in-propresenter-7, opened, page
summary with quotes): after looking a verse up, you "click on this to show it right now". Looking up and showing are
two steps. That the old verse stays on screen during the next lookup follows from this; no page says it in words.

**OpenPresenter.** Every lookup is written into one document, `Bibles/.preview.pro` (`src/app/bible.cpp:637-648`,
`store` at `:628`). Slides are triggered from that same document (`src/qml/BibleView.qml`, `onClicked:
App.trigger(Bibles.previewPath, …)`). So once a verse is live, the next lookup rewrites the live slide.
`BibleView.go()` calls `Bibles.show` for the passage field (Enter), the Book menu and a keyword result. The Slide
Options (`setOpt`) and a change of translation do the same.

**Reproduce.** `Bibles.importFile(<kjv-sample.json>)`; `Bibles.show('Psalm 23:1', {})`;
`App.trigger(Bibles.previewPath, 0)`; `Bibles.show('Psalm 23:2', {})`. Log: live text goes from "1 The LORD is my
shepherd..." to "2 He maketh me...". `blive4.png`: audience preview and stage already show verse 2.

**Why it matters.** The operator prepares the preacher's next reading while the current one is on screen. The church
sees it early, and any search result clicked "to have a look" goes live.

**Fix.** Keep what is live apart from what is being looked up: when the preview document is live, copy it to a second
hidden document and move the live reference there (or write the new lookup to the other of two files). Updating the
live slide is right for Previous/Next Verse on the live passage and, probably, for a change of translation or options
of that same passage. **Test.** e2e: trigger verse 1, type verse 2 and Enter, assert `App.liveText` is still verse 1;
click the new tile, assert verse 2.

## F3. Stage playlist names follow the selection

**ProPresenter.** "Stage layouts" (https://support.renewedvision.com/hc/en-us/articles/360041407794, opened): linked
text "Playlist: Current or next item name, or current or next header". A stage screen serves the people performing, so
"current" is read as what is on air; the page does not say "live" in so many words.

**OpenPresenter.** `src/app/stage.cpp:737-741` uses `app->selectedItem()` for both "Playlist Item" and "Next Playlist
Item".

**Reproduce.** Playlist: Amazing Grace, Holy Holy Holy. Stage layout with Playlist Item and Current Text. Trigger the
first song, then set `App.selectedItem = 1` (a click in the sidebar). `st.png`: the stage shows the lyrics of Amazing
Grace and the item name "holy-holy-holy".

**Why it matters.** Operators click ahead all the time. The band then reads that the next song has started.

**Fix.** Use the live item (`liveItem`), and the one after it for "next"; before anything is live, the selection is a
reasonable fallback. Check the current playlist too: the live one may not be the one open in the sidebar.
**Test.** e2e: the steps above, assert the stage text is still the first item's name.

## U1. Stage linked objects cannot be configured

**ProPresenter.** Stage layouts article (F3, opened): "Slide Count: Current slide number, slides remaining, or total
slides"; linked text is chosen in the Text tab.

**OpenPresenter.** The stage inspector hides the Linked Text section (`src/qml/EditorInspector.qml:433`,
`visible: !insp.stage`), and the OPTIONS block of `src/qml/StageEditor.qml` has nothing for Slide Count. The drawing
code already handles remaining and total (`src/app/stage.cpp:725-731`), but only files from ProPresenter can set them.

**Reproduce.** Stage Editor > + Object > Slide Count: `sc.png`, only font and shape settings.

**Why it matters.** "Slides remaining" is what tells a band or a speaker the end is near. It cannot be chosen.

**Fix.** A "Show" combo for Slide Count (Current / Total, Current, Remaining, Total) that writes
`slidecountsourcetype`. **Test.** e2e: choose Remaining, slide 2 of 7 live, assert the object reads "5".

## U2. No key for a Look or a stage layout

**ProPresenter.** "Custom Key Mapping" (https://support.renewedvision.com/hc/en-us/articles/4412282390547, opened):
shortcuts can "trigger any menu bar command, and more". Looks and stage layouts are menu bar commands (Screens menu).

**OpenPresenter.** `MainMenu.collect` takes only menu `Action`s (`src/qml/MainMenu.qml:31-38`). The Look and stage
layout entries are `MenuItem`s made by a `Repeater`, and `KeyMap::targets` (`src/app/keymap.cpp`) offers clear groups,
macros, props, timers and groups only. So they are not listed.

**Reproduce.** Dump `menuBar.commands` (run `keys`): under Screens there are eight commands and no Look or layout.

**Why it matters.** Switching the Look from the keyboard (lyrics / camera / sermon) is a common wish. Here it needs a
macro made only to carry the key.

**Fix.** Add "Look ▸ name" and "Stage Layout ▸ screen ▸ name" targets to Key Mappings (by UUID, so a rename keeps the
key). **Test.** e2e: map a key to a second look, press it, assert `Screens.liveLook`.

---

## Covered without a finding to report
- **Run in the app:** first start with an empty workspace (empty slide area without a hint, nothing solid to compare),
  Bible lookup with a very long verse (the text shrinks to fit), stage output window (offscreen), Stage Editor.
- **Read in code only:** theme popover, theme apply, theme editor menu, Reflow split and merge, slide editor inspector
  list and canvas snapping, copy and paste of slides between presentations, Key Mappings window, hot key engine,
  arrangement strip, Settings pages, print to PDF, Capture window.
- **Not covered:** the round 6 repairs were not tried again as an operator (announcement loop with media, timer
  formats, dragging from Quick Search); media inspector; find and replace (nothing of the kind in OpenPresenter, and no
  source that ProPresenter has its own on all platforms); capture run; real displays.

## Side notes (not counted)
- A group hot key always goes to the first occurrence of the group in the arrangement (`KeyMap::handle`, `fire`).
  Sources on what ProPresenter does with a repeated chorus contradict each other. Worth checking on a real install.
- The stage has no "current / next header" linked object, which the stage article lists.
- Playlist > Delete (`LibraryPanel.qml`, `playlistMenu`) removes the service order at once, with no question and no
  undo. No source was found for what ProPresenter does.

## Repairs
All five are repaired, with tests in test_e2e, test_outputs, test_core and test_library. The live slide is now followed by its identity (`OnAir`, `Pin`
in `docstore.h`); if it is deleted its picture stays until the next one. The Bible looks up into a second hidden file while the first is
live. Slide Count "current" shows the number alone, as the format says (it was "3 / 7"). Also: the network API controls the video of
the announcements, stage objects for the current and next header, and deleting a playlist that is not empty asks first.
Left: renaming a presentation while it is live loses its place; tool windows opened for one slide still use its index.
