# Audit round 44: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp`, offscreen platform, temporary
data, API on localhost. Line numbers are those of the untouched files under `src/`.

## U1 (behaviour, medium-high). While a question is on screen, the show keys still run the live show
**ProPresenter.** No source found on keys while one of its dialogs is open.
**OpenPresenter.** The show shortcuts ask for the mode, for no text field and for the main window having focus, not for an open
modal dialog (`src/qml/Main.qml:171-172`, `src/qml/MainMenu.qml:121-126`).
**Reproduce.** A playlist with a song, its second slide live. Right-click another playlist that has items > Delete. With the question
"Delete the playlist …?" open, press Right, Left, F1, Right.
**Observed** (live slide row; dialog open throughout). Right 1 → 2; Left 2 → 1; F1 cleared everything (slide layer off); Right put
a slide on screen again (row 2). PgDown, Space, Return went to the dialog's focus and did not move the show. With the Clean Up
dialog (opened by a call, not by clicks) Right, Space and F2 reached the show too.
**Why it matters.** The picture behind a modal question changes in front of the audience while the operator believes the keys
belong to the question; the mouse cannot reach the slides at that moment.
**Fix.** Disable the step keys while a modal popup is open in the main window (one condition in `showKeys`/`stepKeys`, used by the
menu's Next/Previous too). Whether the F-key clears stay as panic keys is a choice.
**Test.** With the question open, Right leaves the live row.
**Confidence: high** for Right/Left/F1 (run, dialog opened by real clicks, keys synthesized). Other dialogs: not run.

## U2 (behaviour, medium). A remote that triggers another song takes over what the operator is working on
**ProPresenter.** Its API names a "focused" and an "active" presentation separately (third-party listings of the API, e.g.
glama.ai/mcp/servers/alxpark/propresenter-mcp). No source found on whether a remote trigger moves the operator's selection.
**OpenPresenter.** A trigger in a presentation that is not selected first calls `setSelectedPath`
(`src/app/networkapi.cpp:321`); a playlist trigger also calls `setCurrentPlaylist` (`:416`). The editor follows the selection
(`src/qml/EditorView.qml:22`).
**Reproduce.** API on. Edit "Plain Song", double-click the text on the canvas, select all, type `Grace and `. From a client:
`GET /v1/library/Default/It%20Is%20Well/1/trigger`. Go on typing `mercy for all of us`.
**Observed.** 204. The editor switched to It Is Well and the text box closed. Plain Song was saved as `Grace and `; the 19
characters typed afterwards are in neither song. The live show did not react to them. In Show mode,
`GET /v1/playlist/Youth/trigger` changed the operator's open playlist and selected song to the remote's.
**Why it matters.** Someone on a tablet or Stream Deck moves the desk operator out of the song (or list) being prepared.
**Fix.** Make the remote's slide live without selecting it (`AppController::triggerAs` already takes path, item and arrangement).
**Test.** After a remote trigger of another song, `selectedPath` and `currentPlaylist` are unchanged.
**Confidence: high** for what happens (run); the expected behaviour has no vendor source.

## F1 (functional, medium). "Next/previous slide of the active presentation" is not in the API
**ProPresenter.** `GET /v1/presentation/active/next/trigger` is one of its endpoints (actionphrase.com/actions/propresenter.html;
github.com/bitfocus/companion-module-renewedvision-propresenter-api/issues/97). A `previous` and `focused` variant: no page opened
that states them.
**OpenPresenter.** The third path part is read as a slide number (`src/app/networkapi.cpp:396-401`).
**Reproduce.** API on, a slide live. `GET /v1/presentation/active/next/trigger`.
**Observed.** `404`, nothing moves; the same for `active/previous` and `focused/next`. `active/1/trigger` answers 204.
`/v1/trigger/next` exists but is another command: it can go on to the next playlist item.
**Why it matters.** A client written for ProPresenter's API that steps inside the live song does nothing here.
**Fix.** Accept `next` and `previous` there, stepping as `AppController::next(true)` / `previous(true)`.
**Test.** The call advances one slide and stops at the last one.
**Confidence: high** (run).

## Covered without a finding to report
Run:
- Slide order after a duplication (point 2): slide 1 of Amazing Grace duplicated by its menu: Space, "next slide" text, API
  presentation and text export all follow the shown order. Theme: slide 1 duplicated, default theme slide "Lower Third" set by a
  call, theme read again: still Lower Third.
- Undo (point 4): 15 changes in one session (duplicate and disable by the slide menu, delete by key, label, hot key, text, go to
  next, slide action, slide and presentation transition, theme, CCLI, arrangement new, order, rename; the rest by calls), 450 ms
  apart, then Ctrl+Z 15 times and Ctrl+Y 15 times: every step gave the snapshot taken then.
- API (point 3): slide, playlist and media-next triggers between mouse clicks; unknown paths answer 404.
- Keyboard (point 5): 30 Tab presses in the main window (no trap, show unmoved); after a click on 19 controls, Right and Space
  stepped the show, except where a menu or popover was open.
- First click after typing (point 1): library filter then a result, media filter then a picture, editor notes then another slide
  in the navigator, object rename then the eye of the same row: one click acted in all.

Not run: point 1 for library, playlist, Media Bin and Audio Bin rename dialogs, Slide Actions, inspector number fields,
arrangement strip, Capture, Bible options; exports other than text, printing, Looks, stage, timelines and the phone page for point
2; clear, timers, messages and looks over the API for point 3; Tab inside dialogs, Enter as default button, menus by Alt, Escape
in most dialogs and popovers.

## Repairs
- U1: while a modal dialog is open in the main window, the step keys, slide numbers, hot keys and mapped keys do not reach the show;
  an output window with the focus still steps it. The clears (F1 to F7) go on working, for an emergency: our choice. Test:
  `aQuestionStopsTheShowKeys`.
- U2: while the editor or Reflow is open, a remote's trigger goes live without changing the operator's selection or playlist. In the
  show view it still selects what it shows, so that Next goes on from there: our choice, no source. `/v1/trigger/next` at the end
  of a song still selects the next item, also while editing. Test: `networkApiControlsTheShow`.
- F1: `next` and `previous` step inside the presentation (`previous` only in the live one). Test: `networkApiControlsTheShow`.
