# Audit round 19: OpenPresenter vs ProPresenter

Runs: copy of the program, offscreen, fresh demo workspace, JavaScript through `--eval`, screenshots and one exported PDF.
The functions behind menus and controls were called; no clicks or keys were sent.
Areas: groups and arrangements, timeline with a playlist arrangement, table and easy views, printing, empty workspace,
long names at 1280x720.

## F1 (functional, high). Group ▸ on a slide moves the slide to another place in the song, and drops it from arrangements
**ProPresenter.** A group is set by right-clicking its first slide and choosing Group (Renewed Vision, "Using Groups and
Arrangements for Presentation Organization",
https://support.renewedvision.com/hc/en-us/articles/360041809973; search extract only). A group covering the following
slides up to the next one is in the older guide
(https://learn.renewedvision.com/propresenter6/working-with-slides/groups-and-arrangements) and in SPEC 3.1.1 [INF].
No source found says that assigning a group ever changes the slide order, and it should not.
**OpenPresenter.** `SlideOps::setGroup` takes the slide out of its group and appends it to the end of the target group
(`src/app/slideops.cpp:202-208`). A group not yet in the file is added after all the others (`:215`, `:229`), so the
slide goes to the end of the song. Arrangements are not told about the new group. The Show grid menu calls it for every
selected slide (`src/qml/SlideGrid.qml:250`, `:116`).
**Reproduce.**
(a) Amazing Grace, slide 2 ("I once was lost"): Group ▸ Pre-Chorus (`SlideOps.assignGroup(path, 1, group)`). The grid
now shows it as slide 7, after "Ending"; "Twas grace" is slide 2.
(b) Slide 1, Group ▸ Chorus: group order goes from `Verse 1|Verse 2|Verse 3|Ending` to
`Verse 1|Verse 2|Verse 3|Ending|Chorus`. Only that slide moves; slide 2 stays in Verse 1.
(c) Playlist item with an arrangement copied from Master, slide 2, Group ▸ Bridge. Stepping through before:
"Amazing grace / I once / Twas grace / …"; after: "Amazing grace / Twas grace / …". The line is never shown.
**Why it matters.** Labelling the chorus of a song is normal preparation. The lyrics come out in the wrong order in
service, or with a line missing in the arranged item, and nothing says so. (Undo was not run; the grid menu goes through
`slideOp`.)
**Cause also known in the code.** Reflow guards against one case, "would move it to the end of its group"
(`src/qml/ReflowView.qml:93`).
**Fix.** Split the group where the slide stands: the slide and those after it in the same run become the new group,
inserted at that position, and every arrangement that holds the old group gets the new one after it.
**Test.** After Group ▸ on a middle slide, `pro::slidesInOrder` gives the same cue order, with and without an arrangement.
**Confidence: high** (run; (a) seen in a picture).

## U1 (behaviour, medium). The printout leaves out the slides' media
**ProPresenter.** No source found on whether its printout includes media.
**OpenPresenter.** `LibraryOps::writePdf` paints only the presentation's background colour and the slide's own objects
(`src/app/housekeeping.cpp:58-67`); media actions of the cue are not painted. The grid shows them.
**Reproduce.** Add a picture to the Media Bin, put it on slide 1 of Amazing Grace and make a media slide with it
(`MediaPlaylists.addToSlide`, `addSlides`). The grid shows the picture behind slide 1 and on the new slide 4. In the PDF
(6 per page) slide 1 is white text on black and slide 4 is a solid black box.
**Why it matters.** A printed run sheet of picture or video slides (announcements, sermon slides) is a page of black
boxes that cannot be told apart.
**Fix.** Paint the cue's picture, or a video's poster frame, under the slide, as the thumbnail does.
**Test.** PDF of a presentation with a media-only slide: that box is not uniformly black.
**Confidence: high** (run, seen). Video was not tried.

## U2 (behaviour, low). A long arrangement name pushes the song title out of the slide header
**ProPresenter.** No source.
**OpenPresenter.** The arrangement name in the header has no width limit and no elide; only the title gives way
(`src/qml/SlideSection.qml:132-143`).
**Reproduce.** Window 1280x720, Amazing Grace, new arrangement named "Christmas Eve candlelight service opening welcome
and announcements 2026 final version". The header reads "Amazi…" followed by the whole arrangement name.
**Why it matters.** The operator cannot read which song is shown.
**Fix.** Give the arrangement name a maximum width (about half the header) and `elide: Text.ElideRight`.
**Test.** Same case: the title is complete.
**Confidence: high** (run, seen).

## Covered without a finding to report
- Timeline playback of a playlist item with an arrangement, browsing to the other item meanwhile: the live item stayed.
- Empty workspace in Show mode: opens, nothing wrong seen.
- Table and easy views: nothing that matters seen.
- Not covered: find/replace, workspace export/import, builds, transposing (only the code read), Bible with two
  translations, notes, drag and drop, props with timers, stage messages, windowed output reopening.

## Repairs
- F1: the order never changes. The slide and those after it in its group become the new group in the same place, also in every arrangement; on the
  first slide of a group the whole group changes.
  Neighbours of the same name become one group, unless an arrangement plays them apart. That the following slides go along rests on SPEC 3.1.1 [INF]. Test: `groupKeepsTheOrder`.
- U1: the PDF has the picture of a slide's media; of a video its poster, if it is known already. Test: `printsTheMedia` (picture only).
- U2: the name of the arrangement takes at most a third of the header (seen in a picture, no test).
