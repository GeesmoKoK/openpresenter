# Audit round 29: OpenPresenter vs ProPresenter

Runs: copy of the built program, fresh copies of the demo workspace, offscreen platform. Mouse and keys were synthesized
inside the program (Qt's `TestCase`); objects were set up by calling the functions.
Areas: fields of the tool windows and multi-line fields, keys after clicking in panels, a small service.
ProPresenter: Right Arrow and Space are Next Slide (source as cited in round 27: Renewed Vision, "Keyboard Shortcuts in
ProPresenter", https://support.renewedvision.com/hc/en-us/articles/360042123293 ; not opened again this round). No source
found or looked up for what a click on a slide does to a focused field.

## F1 (functional, high). While typing in the message text, a click on a slide leaves the keyboard there: show keys dead, text unsaved
**ProPresenter.** See above.
**OpenPresenter.** The "click elsewhere ends the typing" of round 27 only looks at one-line fields (`typedField`,
`src/app/editorops.cpp:384-390`, `inherits("QQuickTextInput")`). The message text is a `TextArea`
(`src/qml/MessagesPanel.qml:107`, `msgText`), which saves only when it loses the keyboard; the show keys are off while it has
it (`typing`, `src/qml/Main.qml:169`).
**Reproduce and observed.** A message with the text `Welcome`. Show mode, Messages tab, Edit, click the message text, press
End, type ` all`. Click the 4th slide: it goes live. Press Space, Right, PgDn.
- The slide on air stays the 4th; the focus stays in the message text, which now reads `Welcome all ` (Space typed into it).
  In a first run Left, `1`+Return and Escape were pressed too: the field took `1` and a line break, Escape did not leave it.
- The stored message is still `Welcome`, so showing it puts the old text on screen.
- F1 (Clear All) still works. Control without typing: a click on a slide, then Space, advances.
- Switching to another Show Controls tab with the field focused: the field is hidden but keeps the keyboard, the text is
  still not stored, and Space after a click on a slide does nothing.
**Why it matters.** The same fault as round 27 F1, in the one multi-line field that sits next to the slides during a show.
**Fix.** Include `QQuickTextEdit` in `typedField` (leaving the slide-canvas editor to its own rules), and end the typing
when the panel is hidden.
**Test.** Type in the message text, click a slide, press Space: the next slide is live and the text is stored. The same
after switching the tab.
**Confidence: high** (run with real clicks and keys).

## F2 (functional, medium). A number box with arrows (spin box) keeps the keyboard after a click elsewhere
**ProPresenter.** See above.
**OpenPresenter.** For an editable `SpinBox` the focused item is its inner text input; `f->setFocus(false, ...)`
(`src/app/editorops.cpp:410`) does not take the keyboard from it (observed; the reason inside Qt was not examined).
Such boxes: the transition time in Messages and Props (`src/qml/MessagesPanel.qml:182`, `src/qml/PropsPanel.qml:51`), Settings (`src/qml/SettingsWindow.qml:60`),
Screens rows/columns/count (`src/qml/ScreensWindow.qml:133-137`, read only).
**Reproduce and observed.**
- Messages tab (editor open) or Props tab: click into the transition time, click the 3rd slide (it goes live), press Space:
  nothing advances, the focus is still in the box. Same result in both tabs.
- Settings, Network: select the port `50001`, type `51000`, click an empty part of the window: the box keeps the keyboard and
  the value is still `50001`. It became `51000` only after a click that moved the focus elsewhere (on a label and its
  field). Closing the window kept what had been applied by then.
**Why it matters.** After setting a transition time the clicker is dead until another control takes the focus.
**Fix.** In the filter, give the focus to something outside the spin box (e.g. the window's content item), not only clear
the inner field's flag.
**Test.** Click into each spin box, click a slide, press Space: the next slide is live. Type, click elsewhere: the value is applied.
**Confidence: high** for Messages, Props and Settings (run). The close-the-window-without-clicking-first case was not run.

## Covered without a finding to report
Run:
- Click into each visible field and Tab, without typing: Screens, Stage Editor (two objects), Calendar with an event, Clear
  Groups, Media Inspector with a picture cue (one text field shown), Settings (General, Screens, Import, Network). No field text changed. Only model
  change: a new calendar event's time lost its seconds (not counted). Fields scrolled out of view were skipped.
- Editor slide notes: clicking the Show mode button while typing keeps the text on screen and the show keys work there
  (whether the notes were stored was not checked separately).
- Keys after clicking an Audio Bin playlist row and its footer button, and the Video Inputs row: Space still advances.
- Alt+G, Alt+E, Alt+S with slide hot keys G, E, S: the slide does not change; the plain letters trigger them.
- A playlist selected while a library song is live: Down selects the first song, Space starts it, Space runs on through the
  songs with headers skipped; F1, F2, Left as expected.
- Text import of three songs (`importText`), a new library, a playlist with headers (made by calling the functions).
- Quick Search opens with Ctrl+F and takes typing (click on a result not run; the row gives the field the keys again, read only).

Not covered:
- Point 2, media drags (cue to a slide, between slides, to another bin playlist) and timeline chips: not run. System drags
  cannot be sent from inside QML and no test binary was built.
- Wheel over fields; type-then-click-another-entry and type-then-close in Props Editor, theme editor, CCLI editor, Screens
  inspector, Calendar, Clear Groups, Stage Editor; Media Inspector with a video or audio cue.
- Point 4 only in part: backgrounds from the bin and the countdown message before the start were not run, and the set-up
  was not done by hand.

## Repairs
- F1: the click elsewhere now ends the typing in multi-line fields too (message text, slide and presentation notes), and the text
  is stored; so does the click on another tab. Text on the canvas, in Quick Edit and in Reflow keeps its own rules. A field that is
  hidden no longer holds the show keys.
- F2: of a number box the whole box gives the keyboard away, and the typed number is applied.
- Test: `textAndNumberBoxesGiveTheKeysBack` (message text, another tab, props transition time). The port in Settings uses the same
  code and was not tested on its own.
