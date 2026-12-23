# Audit round 54: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions `r54*` in a copy of `tests/test_e2e.cpp`, offscreen
platform, temporary data, network API on localhost, Linux, Qt 6.10.3. Where clicks or keys are named they were
synthesized; the rest was done by calling functions or by HTTP requests. Line numbers are those of the untouched `src/`
files. Three functional faults and one UI difference.

## F1 (functional, high). The same song twice in a playlist: with the announcement item on air, Right and Left move the main layer
**ProPresenter.** A presentation sent to the Announcements layer leaves the presentation layer alone (Renewed Vision,
[The Announcement Layer](https://support.renewedvision.com/hc/en-us/articles/360041809953-The-Announcement-Layer), search
extract only). No source found for what the arrows do with the same file in both layers.
**Reproduce** (real clicks and keys). Playlist: Holy Holy Holy, Holy Holy Holy, It Is Well; item 2 Destination >
Announcements. Click slide 1 of item 1, then slide 1 of item 2. Press Right three times, then Left.
**Observed.** Main layer goes 1 > 2 > 3 > 4 > 3 (the words in front of the audience change); the announcement stays on its
slide 1, although item 2 is the selected one.
**Cause.** `src/app/appcontroller.cpp:813` (`next`) and `:852` (`previous`) take the announcement branch only if
`m_live.path != m_selectedPath`: they compare files, not items.
**Fix.** Compare the item (`m_liveUuid` with `m_selectedUuid`), or remember which layer was triggered last.
**Test.** The steps above: the main layer stays on slide 1, the announcement advances.
**Confidence: high.**

## F2 (functional, medium). A remote cannot step the announcement; its "next" starts it again
**ProPresenter.** The API has `/v1/announcement/active`, `/v1/announcement/slide_index` and
`/v1/announcement/active/{next,previous,index}/trigger` ([openapi.propresenter.com](https://openapi.propresenter.com/swagger.json)).
**Reproduce** (HTTP). Trigger an announcement item (`/v1/playlist/<name>/3/trigger`), then
`/v1/presentation/focused/2/trigger`, `/v1/presentation/focused/next/trigger`, `.../previous/trigger`.
**Observed.** Slide 3 goes on air; `next` puts slide 1 on air (twice in a row: always slide 1); `previous` answers 404.
`/v1/announcement/active`, `/slide_index` and `/active/next/trigger` answer 404, and `/v1/presentation/slide_index` is
null. Only `/v1/trigger/next` steps it, and only while the item is selected.
**Cause.** `src/app/networkapi.cpp`, `presentation` routes: `next`/`previous` are relative only when `path` is the main
layer's (`app->livePath()`), otherwise `next` is `trigger(path, 0)`. There are no `announcement` routes.
**Fix.** Step the announcement layer when `path` is `Screens::announcementPath()`; add the `announcement` routes.
**Test.** The requests above: slide 4, then 3.
**Confidence: high.**

## F3 (functional, medium). PowerPoint import gives a whole text box the size of its first run and drops line spacing
**ProPresenter.** Importing as an editable presentation keeps the text and objects (Renewed Vision,
[Importing PowerPoint files natively](https://support.renewedvision.com/hc/en-us/articles/45377042213011-Importing-PowerPoint-files-Natively-within-ProPresenter),
search extract only; older versions say not all formatting converts).
**Reproduce** (`LibraryOps.importFiles`, made-up .pptx). One box: "Heading" 60 pt with 200 % line spacing, then two
paragraphs of 20 pt.
**Observed.** All three paragraphs are 120 slide units (expected 120, 40, 40), line height not set. A sermon slide with a
heading and small body text overflows.
**Cause.** `src/app/importers.cpp:678` keeps only the first `rPr` of a shape, `:908` applies it to the whole document;
`lnSpc` is not read.
**Fix.** Keep size (and bold, colour) per run and `lnSpc` per paragraph.
**Test.** The file above: three paragraphs at 120, 40, 40; the first at 200 %.
**Confidence: high.**

## U1 (UI, medium). The destination button above the slides ignores the item's destination
**ProPresenter.** The target button turns green for a presentation that goes to Announcements (Renewed Vision,
[Understanding the user interface](https://support.renewedvision.com/hc/en-us/articles/360041345954), search extract only).
**Reproduce.** Playlist item Destination > Announcements. Select the item and look at the target button of its section.
Then choose "Presentation" there (function `Screens.setDestination`, what its menu item calls) and click slide 2.
**Observed.** The button reports Presentation and is not tinted, while the list shows the badge and a click goes to
Announcements. After "Presentation" the slide still goes to Announcements.
**Cause.** `src/qml/SlideSection.qml:154-164` reads and writes only the document (`Screens.isAnnouncement` /
`setDestination`); `AppController::announces` also counts the item.
**Fix.** In a playlist, the button shows and sets the item's destination.
**Confidence: high.**

## Covered without a finding to report
Run:
- Point 1: `/v1/trigger/next` from a header-first list through song, media item and announcement to the next song, over a
  missing file, matches what Next does; trigger of a missing item and of a header answers 404; status and layers are right;
  `clear/layer/announcements` then `trigger/next` starts it again. Timeline that triggers the last slide, announcements
  running: Right goes on with the next item. Go To Next on the last slide: Next stays (no source found for going on),
  First and Random work; the announcement loop keeps running beside the song.
- Point 2: highlight on the grid tile; Clear Announcements, then Left (nothing) and Right (first slide); changing the item's
  destination while on air (the next Right goes to the new layer). Playlists were saved, not read again.
- Point 3: chords of a live slide at output and in the stage thumbnails (screenshot). Plain text import: 60 units, default
  line height. No column setting in the schema (read only).
- Point 4: Inspector with two cues changes only the one shown, chosen in its drop-down, as round 32's source describes.
  Rename of the song on air is followed by Next. Delete: its words stay, Right goes on with the next item. Double click on a
  row of the Macros table opens the editor and also ran the macro (synthesized click plus double click counted 2 runs; no
  source, not reported as a fault).
- Point 5 (functions): a group removed from and restored to the live arrangement, the arrangement deleted, text of the live
  slide changed, theme applied to a slide of the song on air: live and next text stayed consistent.

## Not run
Point 2: stage display with an announcement, reading the saved playlist again, badge in a saved and reopened file. Point 3:
timers and messages drawn at 72 dpi. Point 4: Show Controls tiles other than the macro table. Point 5: typing in the Reflow
editor or Quick Edit window (the mode was only switched; the text was set by function).

## Repairs
- F1: the arrows look at the item, not at the file: with the selected item in the announcements layer they move that one, also
  when the same song is on the main layer.
- F2: `next` and `previous` of the presentation in focus step an announcement; new routes `/v1/announcement/active`, `slide_index`
  and `/v1/announcement/active/{trigger, next/trigger, previous/trigger, slide/trigger}`, named as in the protocol's own files.
  The timeline and focus routes of the announcement are not there.
- F3: PowerPoint texts keep size, bold, italics, underline and colour of each run, alignment and line spacing (as a factor) of each
  paragraph, and the reduction PowerPoint made to fit the text. Spacing in points and the space before and after are not read.
- U1: the destination button above the slides and the Destination menu show and set the item of the playlist.
- Tests: `announcementItemOfTheSameSong` and `pptxRunsKeepTheirLook`; run without the repairs of F1, F2 and F3 in turn, they fail.
