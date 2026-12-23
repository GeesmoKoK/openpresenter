# Audit round 11: OpenPresenter vs ProPresenter

Date: 2026-12-23. Binary: a copy of the program as it was (`r11/openpresenter`), not rebuilt. Runs used
`QT_QPA_PLATFORM=offscreen`, `--eval` with a QtTest `TestCase`, pictures grabbed with `grabImage`, and their own root and
XDG folders (`r11/run.sh`, `ROOTN=<root> CFG=<cfg>`). Test pictures were made with a script.

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Foreground media does not behave as foreground: it stays under the next slides, and triggering it leaves the words on top | functional | high |
| F2 | Text being typed in the message editor is thrown away when any message shows or leaves | functional | high |
| U1 | Arrangement strip with many groups: the arrangement itself gets zero width at 1280x720 | UI | high |

---

## F1. Foreground media does not clear, and is not cleared

**ProPresenter.** Search extracts only. Vendor article "What's the difference between Backgrounds and Foregrounds"
(support.renewedvision.com article 360011694154; the page itself asked for sign-in): a background stays while slides
change; triggering a foreground clears the active slide, and triggering a slide clears a playing foreground. The search
extract says the ProPresenter 6 user manual lists the same (manual not opened).

**OpenPresenter.** The only effect of "Foreground" is that the slide's background colour is not drawn
(`src/qml/LayerStack.qml:54`). `MediaEngine::playCue` (`src/app/mediaengine.cpp:136`) starts foreground and background
alike and touches no slide; `AppController::triggerAs` (`appcontroller.cpp:667`) does nothing about the media on air.

**Reproduce.** `fg.js`: a red picture set to Foreground on slide 1 of 3. Trigger slide 1, then slide 2 and 3 (no media):
the picture stays on the output under them (`fg2.png`, slide 3 live, preview still red). `fg3.js`: a slide with words is
live, click the Foreground cue in the Media Bin: the words stay drawn over the picture (`fg3.png`).

**Why it matters.** An announcement video or full-screen picture stays behind the next song until someone finds Clear
Media, and a video started from the bin has old lyrics written across it.

**Fix.** Triggering a slide that brings no media of its own clears a foreground on the Media layer (a background stays).
Triggering a foreground that is not part of the slide being triggered clears the Slide layer. A foreground that sits on a
slide with words stays with that slide. **Test.** The two scripts; assert the media layer is empty on slide 2, a
background cue still survives it, and the slide layer is empty after the bin click.

## F2. Typed message text is lost when another message shows or leaves

**ProPresenter.** No source needed: lost typing.

**OpenPresenter.** `Messages::show`, `hide` and `clearAll` emit `messagesChanged` (`src/app/messages.cpp:413, 439, 447`),
the same signal as an edit. The editor's text area is bound to the stored text (`src/qml/MessagesPanel.qml:108`,
`text: root.msg ? root.msg.text : ""`) and is saved only when editing ends. So the binding writes the old text back
over what is being typed. The cursor stays in the field.

**Reproduce.** `msg2.js`: message "Welcome" with "After Time" 3 s is shown. Select all in the text of another message,
type "Hi", wait. When Welcome leaves, the field is back to `Parent of child {Number}` and nothing was stored. By code,
a message action on a slide, in a macro or calendar event, or F6 does the same.

**Why it matters.** The operator rewrites a notice during the service, it silently turns back into the old one, and
"Show" puts the old words on screen.

**Fix.** Do not overwrite the field while it has the keyboard (set it on change of selected message, and when it has no
focus). **Test.** Type, show and hide another message, assert the typed text is still there and Show displays it.

## U1. Arrangement strip: the order disappears when a song has many groups

**ProPresenter.** No source needed: cut-off control.

**OpenPresenter.** In `src/qml/ArrangementStrip.qml:94-135` the group palette is a plain `Row` that takes its full
width; the arrangement list (`id: seq`, `fillWidth`) gets what is left.

**Reproduce.** `strip.js`, window 1280x720, media bin open or not, nine groups (Intro, Verse 1-3, Pre-Chorus, Chorus,
Bridge, Tag, Ending), one arrangement, open the strip. Measured: strip 698 px, palette 522 px, arrangement list **0 px**.
The last palette token is cut off too (`strip.png`).

**Why it matters.** The song order cannot be seen, reordered or trimmed at the smallest supported window size.

**Fix.** Give the arrangement list its own row (or a guaranteed share) and let the palette wrap or scroll.
**Test.** Nine groups at 1280x720: list width at least 200 and every palette token inside the strip.

---

## Covered without a finding to report
- **(c)** Message with a text token: the value field keeps what is typed while another message leaves. Timer and clock
  tokens: code only.
- **(d)** Run: theme applied to a whole song, theme text size and box changed and a shape added, applied again (live):
  new box, no duplicates, words kept, live place kept; theme box renamed and applied again.
- **(f)** Run: the same song twice in a playlist with two arrangements (one repeats a verse), Next across both, one
  arrangement deleted while its item was live.
- **(g)** See F1. Media bin import and Foreground setting run with pictures; loop settings and clear groups: not run.
- **(h)** Stage controls and layout thumbnails seen with a live slide; several stage screens, chords, notes: not run.
- **(i)** Menus compared with the vendor's shortcut article (opened, article 360042123293): no new difference held up.
- **(b)** Editor multi-object operations: code only (round 10 ran them). **(e)** Not run.

## Side notes (not counted)
- Previous (Left, Page Up) on the first slide of a playlist item does nothing, although Next crosses to the next item
  (`AppController::previous`, run in `arr.js`). No source found for what ProPresenter does; worth a real install, as
  clickers only have these two keys.
- Delayed actions still run after Clear All (round 10 note): one search again found no source.
- Select All, then Delete or Cut, also removes locked objects (`editorops.cpp`, `removeSelected`; code reading).
- An arrangement deleted while another playlist item uses it: by code reading the strip of that item is named "Master"
  but is editable and empty.
- Fields of other panels bound the same way as F2 (timer names, durations) were not tried.
- F1 was run with pictures, not with a video.

## Repairs
All three are repaired, with tests in test_e2e.
- F1: a slide without media of its own takes a Foreground off the Media layer; a Background stays. A Foreground that is triggered by itself (Media Bin,
  playlist, macro or calendar) clears the Slide layer. One that comes with a slide, by its actions or a macro of them, stays under its words.
- F2: message, timer, prop and calendar fields keep what is being typed when the list changes by itself. Another message picked meanwhile: the text is
  saved to the message it was typed for.
- U1: the group palette has a row of its own that wraps; the arrangement has the full width.
