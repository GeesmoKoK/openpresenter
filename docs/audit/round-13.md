# Audit round 13: OpenPresenter vs ProPresenter

Date: 2026-12-23. Binary: `build/openpresenter`, not rebuilt. Repo not changed.
Runs: `st/way.sh` (pictures) and `r13/run.sh` (same, without `--screenshot`, for key tests).

Trap for later rounds: with `--screenshot`, the program quits 2.5 s after start. A script that waits (`T.wait`) past that
point gets dead key shortcuts. Key tests must run without `--screenshot` and end with `Qt.quit()`.

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Bible mode: clicker, arrows and Space do not move through the verses | functional | OpenPresenter high, ProPresenter medium |
| F2 | The slide view does not follow the live slide; past the last visible row it is off screen | functional / UI | OpenPresenter high, ProPresenter medium |
| U1 | Every drop-down cuts the tails of g, p, y: "Stage" reads "Staqe" | UI | high |

---

## F1. Bible mode: clicker and keys are dead

**ProPresenter.** Right Arrow is Next Slide (vendor article "Keyboard Shortcuts in ProPresenter",
support.renewedvision.com article 360042123293; search extract here, the page was opened in round 11). The Pro5 user
guide says a remote's Next works like Space / Right (search extract). The vendor article "Using Bibles in ProPresenter"
(360041347594, opened) says nothing about keys, so that they also work on Bible slides is an inference: they are
ordinary slides there.

**OpenPresenter.** `showKeys` is true only in Show mode (`src/qml/Main.qml:169`); Space, PgDn, PgUp, Enter and the menu's
Right / Left (`src/qml/MainMenu.qml:118-119`) all depend on it. Also, clicking a verse tile
(`src/qml/BibleView.qml`, `onClicked: App.trigger(...)`) leaves the cursor in the passage field, so Space is typed there.

**Reproduce.** `r13/b7.js` (`bash r13/run.sh b7 "$(cat b7.js)"`): import `kjv-sample.json`, Bible mode, type
"Psalm 23:1-2", Enter, click verse 1, press Space: live stays on verse 1 and the field becomes "Psalms 23:1-2 ".
Take the focus out of the field, press Space, PgDn, Right: still verse 1. `App.next()` itself goes to verse 2.
Picture: `st/r13_bibleview.png`. SPEC §5.6 rule 1 says these keys work whenever the focus is not in a text input.

**Why it matters.** A long reading during the sermon: the preacher's or operator's clicker does nothing, and the next
verse has to be found with the mouse.

**Fix.** Let next / previous (Right, Left, Space, PgDn, PgUp) work in Bible mode too, and leave the passage field when a
verse tile is clicked. Do not just widen `showKeys`: Delete, Enter, Up/Down and hot keys act on the hidden Show view.
**Test.** The script above; assert verse 2 after Space, and the field unchanged.

## F2. The live slide scrolls out of sight

**ProPresenter.** Third-party evidence only: in bitfocus/companion-module-renewedvision-propresenter-api issue 25
(opened) a user expects the interface to scroll to a triggered slide, as it did before, and reports it as a bug that it
did not (with Continuous Playlist on macOS); a developer confirms it as a bug. No vendor page found.

**OpenPresenter.** `showRow` (`src/qml/SlideGrid.qml:102`) is called only for "number + Enter" (`:123`). Next / Previous
(keys, clicker, auto-advance, API) never scroll. Scrolling between playlist items exists; inside a song it does not.

**Reproduce.** 1280x720, media bin open. (a) Table view, Amazing Grace, trigger slide 1, Next six times: slide 7 is live,
the table still shows slides 1-3 (`st/r13_f_table2.png`). (b) Grid view, the same song with its slides duplicated twice,
Next 14 times: row 14 is live, the grid shows 1-8 (`st/r13_long.png`).

**Why it matters.** The operator advances with the keyboard and loses the orange frame: they cannot see which slide is
on air or what comes next, or click the right one.

**Fix.** In `SlideGrid.qml`, when the live row changes and the live presentation is in view, call `showRow(liveRow)`
(it already keeps the row clear of the glass footer and leaves a visible row where it is). Not on every `liveChanged`,
so that a user who scrolled ahead is not pulled back by unrelated updates. **Test.** The two cases; assert the live tile
lies inside the view above the footer.

## U1. Drop-downs cut the text

**ProPresenter.** No source needed: cut-off text.

**OpenPresenter.** `src/qml/ComboBox.qml` sets the control's `topPadding` / `bottomPadding` to 0 but not `padding`. The
Basic style's inner text field uses `topPadding: 6 - control.padding`, and `padding` is 0, so it gets 6 + 6 px and only
12 px of a 24 px box remain for a 15 px line. The descenders are clipped. Measured in the app: padding 0, inner
top/bottom 6/6, height 24, content height 15.

**Reproduce.** Main window at any size: the stage layout drop-down reads "Staqe" (`st/r13_main.png`, `r13/a4.png`);
"All Props" and the audio "Stop" lose the tail of the p (`r13/a3.png`, `r13/a2.png`). Before / after with the inner
paddings set to 0 at run time: `r13/combo_before_after.png`. The same component is used in Settings, inspector,
Screens, etc. It predates commit 2027bcc (top and bottom padding were already 0 there).

**Why it matters.** Screen, layout, theme and playlist names are picked from these boxes; g, p, q and y look like other
letters, also in names with them in Spanish or English.

**Fix.** One line in `ComboBox.qml`: add `padding: 6` (the four explicit paddings keep the control's own values).
**Test.** For a drop-down, `contentItem.height - topPadding - bottomPadding >= contentItem.contentHeight`.

## Repairs
- F1: Next and Previous (arrows, Space, PgDn, PgUp) also work in the Bible view when something is live, and never go from the last verse to a song of
  the playlist. A click on a verse leaves the passage field. The other keys stay with the slide view. Test: `keysStepThroughTheVerses`.
- F2: the slide view keeps the live slide in sight, also after its own size changes. Test: `theViewFollowsTheLiveSlide`.
- U1: the text of the drop-downs has its full height. Test: `dropDownsDoNotCutTheText`.
- Found on the way: several files dropped on the exact middle of a slide added only the first one.
