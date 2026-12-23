# Audit round 27: OpenPresenter vs ProPresenter

Runs: copy of the built program, fresh copies of the demo workspace, offscreen platform. Mouse and keys were synthesized
inside the program (Qt's `TestCase`); objects were set up by calling the functions.
Areas: the show keys after typing, mouse drags, fields that save when they lose the keyboard.

## F1 (functional, high). After typing in a field, clicking a slide leaves the keyboard there: Space and the arrows are dead
**ProPresenter.** Right Arrow and Space are Next Slide (Renewed Vision, "Keyboard Shortcuts in ProPresenter",
https://support.renewedvision.com/hc/en-us/articles/360042123293 ; Space from the vendor's "Volunteer Operator's Guide to
ProPresenter 7", https://renewedvision.com/blog/volunteer-operators-guide-to-propresenter-7 ; both seen as search results,
pages not opened). No source found for what a click on a slide does to a focused field.
**OpenPresenter.** A slide is triggered by a mouse area that takes no focus (`hit`, `src/qml/SlideSection.qml:58`). While a
text field has the focus, `typing` is true and the show keys are off (`src/qml/Main.qml:169-172`, `:154`).
**Reproduce.** Show mode, Stage tab, type `nursery 12` in the stage message, press Return (sent). Click a slide: it goes
live. Press Space, PgDn, Right, Down, Left, `1`, Return.
Observed: the slide on air never changes, the focus stays in the message field, and the field reads `nursery 121 ` after
them. Escape does not leave the field, and a click on the preview does not either. The same after typing in a timer's name,
the library Filter and the media Filter. F1 and F2 (clears) still work. Control without typing: Space advances.
A click on a library row or on the empty area of the media grid does release the field.
**Why it matters.** The natural way back to the show is a click on the next slide; after it the clicker is dead, and the
keys pile up in the field (a further Return in the stage message is the field's "send").
**Fix.** A click on a slide takes the focus from a text field, as the Bible view already does (`src/qml/BibleView.qml:137`).
**Test.** For each of the four fields: type, click a slide, press Space: the next slide is live and the text is unchanged.
**Confidence: high** (run with real clicks and keys).

## F2 (functional, high). Dragging in the library drops where the drag label is, not where the pointer is
**ProPresenter.** No source looked up. Adding to another playlist than the one pointed at is a fault in any case.
**OpenPresenter.** The label is moved by `drag.target` of the row's mouse area (`src/qml/LibraryPanel.qml:215`, `:367`),
which starts moving it only once the drag has begun, so it stays behind the pointer by the distance of the first movement
(`drag.smoothed` is left at its default, read in code). The drop is taken from the label (`:139`).
**Reproduce.** Two playlists, Easter above Sunday. Drag a song from the library straight up to a playlist name.
Observed (pointer movement per mouse event, pointer position, label position at release):
| per event | pointer on | label | result |
|---|---|---|---|
| 6 px | Sunday, y=160 | y=172 | added nowhere |
| 24 px | Sunday, y=160 | y=184 | added nowhere |
| 48 px | Sunday, y=160 | y=208 | added nowhere |
| 24 px | **Easter**, y=136 | y=160 | added to **Sunday** |

Moving sideways first and then up adds to the playlist pointed at, because the lag is then horizontal. In a playlist of 15
items, the fourth dragged straight to above the first landed second.
**Why it matters.** A song goes into the wrong playlist, or nowhere, without a word. Rows are about 24 px high, so even the
smallest lag (about the drag threshold) is half a row.
**Fix.** Keep the label at the pointer (set its position from the mouse while dragging, or `drag.smoothed: false`).
**Test.** Press on a library row, move up in one step and in many, release on the first of two playlists: that one gets it.
**Confidence: high** (run with synthesized mouse events; not tried with a physical mouse).

## U1 (behaviour, medium). A name typed in an editor is dropped when another entry is clicked or the window is closed
**ProPresenter.** No source found. Losing typed text without a word is a fault in any case.
**OpenPresenter.** The field's `text` is bound to the selected entry and saved only in `onEditingFinished`
(`src/qml/LooksWindow.qml:77`, `src/qml/ScreensMasksWindow.qml:49`, `src/qml/MacrosEditor.qml:23`). The list rows take no
focus, so the binding replaces the typed text first.
**Reproduce.** Looks window: in the header, type `Worship` over `Default`, click the look `Camera`.
Observed: the field reads `Camera`, still focused; the looks are still `Default`, `Camera`. Typing again and closing the
window: still `Default`. Masks window: `Organ` typed over `Pillar`, the same both ways. Macros editor: `Homily` typed over
`Sermon`, the editor switched to another macro (by setting its macro from the script) and back: `Sermon`.
**Fix.** Commit the field before the selection or the window changes (the Calendar list does it,
`src/qml/CalendarWindow.qml:63`).
**Test.** Type a name, click another row (and, separately, close the window): the first entry has the new name.
**Confidence: high** for Looks and Masks (run), medium for the Macros editor (not switched by a click).

## Covered without a finding to report
Run:
- Timers tab: clicking through every field of a countdown, a countdown to time and an elapsed timer without typing changed
  nothing. Typed text stayed while another timer started.
- Library drags: a song to a playlist sideways, a playlist item reordered in a short list.

Not covered:
- Media drags (to a slide, between slides, between bin playlists): a synthesized drag of a media cell did not start, so
  nothing can be said. Drag of a playlist in the outline, drag of files from outside: not run.
- Slides have no drag to reorder (noted in rounds 2 and 3).
- Fields of Media Inspector, Props Editor, Stage Editor, Messages, Calendar, Screens inspector, Settings and theme editor:
  not run. Several use the same bound-`text` pattern as U1 (read only).
- Page Up, keypad digits, hot keys: not run.

## Side notes (not counted)
- Escape in the middle of a library drag does not cancel it: the release still adds the song (run).

## Repairs
- F1 and U1: a click anywhere else in a window ends the typing in a one-line field first, and closing the window does too, so the
  text is saved for its own entry and the keys go back to the show. Fields in popups and clicks on the menu bar are left as they
  were. In every window (`EditorOps::eventFilter`). Test: `aClickElsewhereEndsTheTyping` (stage message, library filter, Looks).
- F2: the drag label stays under the mouse, in the library and in the arrangement strip. Test: `songsDropWhereTheMouseIs`
  (library to playlist).
- Not repaired: Escape does not cancel a drag.
