# Audit round 53: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions `r53*` in a copy of `tests/test_e2e.cpp`, offscreen
platform, temporary data, silent files only, Linux, Qt 6.10.3. Where clicks, keys or drags are named they were synthesized;
the rest was done by calling functions. Line numbers are those of the untouched `src/` files. Three functional faults; no
UI difference found.

## F1 (functional, high). Destination > Announcements on a playlist item does nothing: the slides replace what is on the main layer
**ProPresenter.** A target button sends a presentation to the Presentation or the Announcements layer; it turns green, and
announcement slides leave the presentation layer alone (Renewed Vision,
[Understanding the user interface](https://support.renewedvision.com/hc/en-us/articles/360041345954) and
[The Announcement Layer](https://support.renewedvision.com/hc/en-us/articles/360041809953-The-Announcement-Layer), search
extract only).
**Reproduce** (real clicks, menu included). Playlist: Amazing Grace, Holy Holy Holy, It Is Well. Click slide 2 of Amazing
Grace. Right-click Holy Holy Holy, Destination > Announcements (the green badge appears). Click its first slide.
**Observed.** Item reports `announcements` = true; Holy Holy Holy is now the presentation on the main layer; announcement
layer empty. The words of the song are replaced by the announcement.
**Cause.** `src/app/importers.cpp:1876-1883` stores the destination on the playlist item. `src/app/appcontroller.cpp:770`
(`triggerAs`) and `src/app/screens.cpp:901-905` (`isAnnouncement`) read only the document's `content_destination`; the
item's value is read only to draw the badge (`src/app/appcontroller.cpp:400`).
**Fix.** When a slide is triggered from an item, the item's destination counts (and Next/Previous ask the same question).
**Test.** The steps above: Amazing Grace stays on the main layer, Holy Holy Holy slide 1 is on the announcement layer.
**Confidence: high.**

## F2 (functional, high). The item on air is removed from the playlist: at the end of that song, Next starts the service again
**ProPresenter.** No source found for this case.
**Reproduce.** Playlist: Amazing Grace, It Is Well (on air, last slide), Holy Holy Holy. Right-click It Is Well, "Remove from
Playlist" (menu clicked). Press Right.
**Observed.** Amazing Grace, slide 1, goes on screen. Same with four items and `removePlaylistItem` on the second (function):
the first item of the playlist, not the one that followed the removed one.
**Why it matters.** Tidying the list during the last song is ordinary; the next click shows the opening song.
Control: moving the item on air (`movePlaylistItem`) is followed correctly.
**Cause.** `src/app/appcontroller.cpp:811` takes `from` from `m_selectedItem` / `m_liveItem`; both are -1 once the item is
gone (`followItems`, `:705-718`), so the walk at `:816` starts at item 0.
**Fix.** When the item on air is removed, remember its place (the next item becomes what follows), or do nothing at the end.
**Test.** The steps above end on Holy Holy Holy, or stay on It Is Well; never on Amazing Grace.
**Confidence: high.**

## F3 (functional, medium-high). Next that reaches an announcement item never gets past it
**ProPresenter.** No source found for which layer the arrows move after the playlist runs into an announcement.
**Reproduce** (keys). The same playlist, Holy Holy Holy marked as announcement in the document itself
(`Screens.setDestination`, as an imported file may be). Click the last slide of Amazing Grace. Press Right 14 times.
**Observed.** Right 1 to 6 go through the six announcement slides; Right 7 to 14 change nothing. The song's last slide stays
on the main layer and It Is Well is never reached. Only the mouse gets out.
**Cause.** `src/app/appcontroller.cpp:796-800`: while the selected presentation is an announcement, `next()` only steps the
announcement layer and returns, also on its last slide.
**Fix.** When the announcement was reached from the playlist and is on its last slide, go on with the following item.
**Test.** After the last announcement slide one more Right puts It Is Well on the main layer.
**Confidence: high** (run). Repair together with F1, or F1's repair will bring this trap to items marked in the playlist.

## Covered without a finding to report
Run:
- Point 1: the live slide disabled (slide menu) or cut (Ctrl+X), then Right, Left, Ctrl+Z; double click on another song's item,
  on a media item and on a slide during a song (the slide goes on air and the editor opens; arrows do not run the show there).
- Point 2, twice from the top by clicks: header, song, media item (one click shows it, double click runs it), announcement
  slide, countdown Start, message Show, prop, look, macro, Clear All. Both rounds gave the same states.
- Point 3: placeholder, header and a missing presentation are passed over; the live item moved down is followed; the same
  song in two playlists inside a folder goes on in the playlist it was started from.
- Point 4: coloured strike-through shows in preview and after save and reload; a drag in the editor returns to the slide
  centre when brought within 3 px of it.
- Point 5 (functions for settings and triggers): video with In 1, Out 2, rate 2, loop 3 times plays three times from 1.0 to
  2.04 s; the end behaviours stored 0, 1, 2 were played, 2 clears the media; an audio playlist goes on over two songs.

## Not run
Point 1: double click on a Show Controls tile; delete and rename of the song on air (rounds 47-49). Point 3: network API, auto
advance and timeline at the end. Point 4: stage chords, timers, messages and imported texts at 72 dpi; columns (no text
column setting found in the renderer or schema, read only); the guide lines themselves. Point 5: Media Bin inspector with
several selected; the picture of each end behaviour.

## Repairs
- F1 and F3: an item whose Destination is Announcements goes to the announcements layer, for clicks, Next, Previous, its loop and
  its actions; on its last slide Next goes on with the following item of the playlist. Test: `announcementItemsOfAPlaylist`.
- F2: when the item on air is removed, what followed it comes at the end of the song (or what follows that one, if it is removed too);
  after the last one nothing happens. A song started from outside the playlist in view no longer goes on with the first item of that
  playlist. Test: `nextAfterTheItemOnAirWasRemoved`.
- A warning of a slide section that was being taken away is gone.
- Both tests fail without the repairs.
