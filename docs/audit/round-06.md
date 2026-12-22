# Audit round 06: OpenPresenter vs ProPresenter

Date: 2026-12-22. Binary: a copy of the program as it was (`r6/openpresenter`), not rebuilt. Fixtures: `tests/fixtures/pro7/*.pro`,
two test pictures made with ffmpeg (blue `worship.png`, red `announce.png`). Runs used `QT_QPA_PLATFORM=offscreen`,
`--screenshot`, `--eval`, and their own `OPENPRESENTER_ROOT` and XDG folders (`run.sh <name> "<js>"`, `ROOTN=<root>`).

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Media of an announcement slide plays on the presentation's Media layer and replaces the song's background | functional | medium-high |
| F2 | A timer's display format (hours, minutes, seconds, milliseconds) cannot be chosen anywhere | functional | high |
| U1 | Quick Search results cannot be dragged into a playlist | UI | medium-high |
| U2 | The Announcements transport has only previous / next: no play, pause, scrub or time | UI | high |

---

## F1. Announcement media takes over the presentation background

**ProPresenter.**
- "The New Announcements Layer in ProPresenter" (https://www.renewedvision.com/tutorials/the-new-announcements-layer-in-propresenter-7,
  page opened, summary only): looping graphics on one screen while the main output shows on another.
- "Understanding the ProPresenter User Interface" (https://support.renewedvision.com/hc/en-us/articles/360041345954, opened):
  the transport can be switched to show the playback controls of the Announcement layer, apart from the slide and media ones.
- "How do I create a looping presentation?" (support article 360011694134, search extract only, the page asks for sign-in):
  videos in an announcement loop are best as Foregrounds, and the Go To Next timer then starts when the video ends.
- Not found: a sentence that says in so many words "announcement media does not touch the Media layer". It is inferred
  from the separate layer and its own transport. SPEC 4.6 says the same ("Independent transport").

**OpenPresenter.** `AppController::triggerAs` (`src/app/appcontroller.cpp:617-620`) sends the slide to the announcements
layer, then emits `cueTriggered`. `Actions::runCue` runs the slide's Media action with no destination, and
`MediaEngine::playCue` (`src/app/actions.cpp:529-530`) puts it on the one Media layer. The announcements layer
(`src/qml/LayerStack.qml:102-112`) draws only the slide.

**Reproduce.** Add `worship.png` as a media action to slide 1 of Amazing Grace and `announce.png` to slide 1 of Blank Slides;
`Screens.setDestination(blank, true)`; `App.trigger(song, 0)`; `App.trigger(blank, 0)`.
Log: song media `worship.png`; after the announcement, media `announce.png`, live song still Amazing Grace.
`annshot.png`: the Audience preview shows the lyrics of Amazing Grace over the red announcement picture.

**Why it matters.** The usual setup is lyrics in the room and the loop in the lobby. Every advance of the loop would
change the background behind the lyrics in the room, and a lobby screen with the Media layer off in its Look would not
show the loop's pictures or videos at all.

**Related, read in code only.** A loop video with "Go to Next after the video ends" never advances:
`Actions::autoAdvanceSeconds` (`actions.cpp:415-421`) gives 0 for After Action, and `onMediaEnded` looks only at
`App.livePath`, never at the announcement.

**Fix.** An announcements media channel drawn inside the announcements layer (under its slide). Route the media and clear
actions of a slide that was triggered as an announcement there; Clear Announcements clears it, Clear Media does not.
Advance the loop when that video ends. **Test.** e2e: the steps above; assert the Media layer still holds `worship.png`,
the announcements layer holds `announce.png`; a 1 s video with After Action advances the loop.

## F2. No timer format options

**ProPresenter.** "How to Create a Countdown for an Audience Screen"
(https://support.renewedvision.com/hc/en-us/articles/360050786794, opened): Format settings for hours, minutes, seconds
and milliseconds, each with choices (with or without leading zero, only when not zero, hidden and folded into the next
unit), so a countdown can read 1:15:00, 75:00 or 4500.

**OpenPresenter.** The data and the formatter exist (`rv.data.Timer.Format`, `timermath::format`, `src/app/timers.cpp`),
but no control writes them. Linked Text offers only the timer's name (`src/qml/EditorInspector.qml:435`; "Format" at `:436`
is for the clock only). The Stage Editor has Format for the clock only (`src/qml/StageEditor.qml:229`). Messages use
`timermath::defaultFormat()` unless the file already had one (`src/app/messages.cpp:323`). The Timers panel has none
(`src/qml/TimersPanel.qml`). Searched for `format`, `set_format`, `mutable_format`, `timer_format` in `src/`.

**Reproduce.** Edit mode, select a text box, Linked Text > Timer: one combo with the timer's name (confirmed in code; the
section is below the fold in `fmt.png`).

**Why it matters.** "Service starts in 0:00:45", "5:00" or "300" is the most visible choice of a pre-service countdown,
and every countdown is stuck on one style.

**Fix.** Four combos (Hours, Minutes, Seconds, Milliseconds) shown for a timer link in the Linked Text section, in the
Stage Editor's timer object and on a message's timer token; store in `timer_format` / `TokenValueTimer.format`. Video and
audio countdown can use the same. **Test.** e2e: set minutes to hidden and assert the text of a 05:00 countdown is "300";
save, reload, assert it is kept.
**Related, not counted:** colour triggers can be typed only in the Stage Editor (`StageEditor.qml:228`), not for a timer
on an audience slide.

## U1. Quick Search results cannot be dragged into a playlist

**ProPresenter.** "Volunteer Operator's Guide to ProPresenter 7"
(https://www.renewedvision.com/blog/volunteer-operators-guide-to-propresenter-7, opened, video transcript): in Search,
songs can be dragged straight into a playlist. SPEC 1.3 also says "Drag presentations from library/search onto a playlist".

**OpenPresenter.** `src/qml/SearchWindow.qml` is a modal popup over the dimmed main window; its rows have a click and a
double-click only (`:64-66`). No drag, no right-click menu, no add button. The one way to add is Ctrl+Enter, written in
small grey text at the bottom, and only into the playlist selected before opening.

**Reproduce.** Ctrl+F, type "grace": `search.png`.

**Why it matters.** A volunteer building Sunday's order searches a song and drags it to its place. Here nothing moves.

**Fix.** Make the popup non-modal (or a tool window), give rows the same drag data as library rows so a playlist name or a
position accepts them, and add "Add to Playlist" on right-click. **Test.** e2e: drag a result onto a playlist, assert the
item and that the search stays open.

## U2. Announcements transport cannot control the video

**ProPresenter.** Interface article in F1 (opened): the transport can be switched to the playback controls of the
Announcement layer and the Audio layer.

**OpenPresenter.** With "Announcements" chosen, the row with play/pause, skip, go to end, time and scrubber is hidden
(`src/qml/PreviewPanel.qml`, `visible: root.transportLayer !== "announcements"`), leaving Previous, Next and a name.

**Reproduce.** Click "Announcements" above the transport (read in code).

**Why it matters.** The operator cannot pause or cut short a lobby video.

**Fix.** Depends on F1: show the same transport row for the announcements channel, keep previous / next beside it.
**Test.** e2e: play a video announcement, assert the position moves and pause stops it.

---

## Covered without a finding to report
- **Run in the app:** message with a text token typed and "Show" clicked without Enter (the value is shown:
  `Child 42`), Quick Search, announcement trigger over a live song, Edit mode with a linked text.
- **Read in code only:** Messages panel and engine, Timers panel, Props panel (collections, auto clear), Bible view,
  arrangement strip and manager, clear row and transport, preview screen picker, Looks popover, stage picker and stage
  message, Capture window.
- **Not covered:** capture or streaming run, slide editor inspectors beyond Linked Text, theme editor, audio bin and media
  inspector (round 4), hot keys, Reflow.

## Side notes (not counted)
- ProPresenter pages on the announcements layer mostly ask for sign-in; F1 should be checked on a real ProPresenter if
  one is ever at hand.
- learn.renewedvision.com did not resolve.

## Repairs
All four are repaired, with tests: F1 `announcementMedia`, `announcementVideoLoop`, `announcementMediaHasItsOwnLayer`; F2 `timerFormats`,
`timerFormatChoices`; U1 `searchResultsDragIntoAPlaylist`; U2 `announcementsTransport`. Also: the show keys work from an output
window (`outputWindowsRunTheShow`), and stage countdowns and playback markers can follow the video of the announcements.
Left: the network API has no transport for announcements; no setting for audio while an announcement video plays.
