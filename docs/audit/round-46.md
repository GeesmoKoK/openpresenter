# Audit round 46: OpenPresenter vs ProPresenter

Runs: build of the last commit (own copy), throw-away functions in a copy of `tests/test_e2e.cpp` and the built program on a
throw-away workspace, offscreen platform, temporary data, API on localhost. Line numbers are those of the untouched files
under `src/`. Two findings only; no UI finding held up.

## F1 (functional, high). "New Presentation…" asks nothing, and the name the operator then types drives the live show
**ProPresenter.** New Presentation opens a dialog that includes the choice of playlist. Source: a web search summary of the
7.15 release notes (a fix for presentations not added "to the playlist selected in the New Presentation dialog"); the page
itself refused the fetch (403), and I found no Renewed Vision article for the Ctrl/Cmd+N dialog.
**OpenPresenter.** File > New Presentation… (Ctrl+N), despite the ellipsis, creates `Untitled` at once
(`src/qml/MainMenu.qml:59`). The library "+" menu's command of the same name does open a name box
(`src/qml/LibraryPanel.qml:582-594`) and adds to the playlist. With no box open, Space and the other show keys stay active
(`src/qml/Main.qml:171-181`).
**Reproduce.** Playlist with Amazing Grace, slide 1 live. Press Ctrl+N. Type `Be Thou My Vision`, press Return.
**Observed.** No dialog. `Untitled.pro` is made and selected; the playlist still has 1 item. After the first space the live
presentation is `Untitled`, empty text, slide layer on. After the second it is Amazing Grace, slide 1; after the third,
slide 2. The library has no presentation of the typed name.
**Why it matters.** Adding a song during the service blanks the words on the wall, then jumps the current song.
**Fix.** Let the menu command open the same dialog as the "+" menu.
**Test.** Ctrl+N shows the name box; typing a name with spaces leaves live presentation and slide unchanged; the new
presentation has that name.
**Confidence: high** (run with synthesized keys).

## F2 (functional, low). The API reports no stage layout while the stage screen shows one
**ProPresenter.** No source.
**OpenPresenter.** `GET /v1/stage/layout_map` reads the stored assignment only (`src/app/networkapi.cpp:522-523`); the screen
and the Stage panel fall back to the first layout (`src/app/stage.cpp:354-359`).
**Reproduce.** New workspace; ask for the map. Then assign a layout of your own, delete it, ask again.
**Observed.** `"layout":null` both on the new workspace and after the delete, while the screen shows `Current/Next` and the
panel marks it. After an assignment the answer is right.
**Why it matters.** A remote or control surface shows no layout for a screen that has one.
**Fix.** Use the same fallback in the route.
**Test.** On a new workspace the map names the first layout.
**Confidence: high** (run).

## Covered without a finding to report
- Point 1 (run): in the editor, after typing in X, one click on an object-list row, on Y, on an inspector tab and on the Show
  button kept the value; the object-list row and Y were also seen to take the click (the tab switch was not confirmed, and the
  click on the slide navigator gave no usable result). Capture: bitrate typed, one click on Container saved it. Bible Options:
  the number box is not typed into; the check box took the click. Read only: the Audio Bin and arrangement strip have no
  inline text field, and playlist rename is a dialog.
- Point 2 (run): macros, props, looks, stage layout assignment and stage message over the API match the screens (except F2);
  Next, timer start and a macro trigger work with the New Presentation box or Settings requested. The New Presentation box in
  that run was the Ctrl+N of F1, which opens none, so only Settings counts as "a dialog open".
- Point 3 (run): Macros, Timers, Messages, Props, Media and the workspace file, each cut by 20 bytes: every one got a
  `.damaged-` copy and a notification, and the program started. Messages and Props came up with what could still be parsed
  (one name cut short), Timers, Media playlists and looks with defaults.
- Point 4 (run, partly by calls): two songs typed in Reflow with Alt+Return, groups from the slide menu's actions, timer,
  message, Looks window, stage panel, run forward and back, a word corrected in Reflow while live (the live text follows).
  Friction: a new workspace has no theme, so Looks offers only "No Theme" and a lower-third look needs a theme made first.
  Not run by hand: header from its menu, arrangement, slide background, message with a countdown token, choosing a
  lower-third theme.
- Point 5 (run): minimum size is 1280x720 (1024x700 can only be forced without a window manager). Show, Edit, Reflow, Bible
  and the Show Controls tabs, a very long name, 60 playlists, 30 lines on a slide: names are elided, lists scroll. With the
  Media Bin open at minimum size the playlist list shows under two rows. The 40-group menu opens within the window; its
  wheel scrolling could not be established with synthesized wheel events, so nothing is claimed either way.
- Read only, minor: File > New Library creates "New Library" without asking a name (`src/qml/MainMenu.qml:60`), the "+" menu
  asks (`src/qml/LibraryPanel.qml:446`).

## Repairs
- F1: File > New Presentation, New Library, New Playlist and New Playlist Folder, and the same commands of the library's menus, ask
  for the name first, in one place (`askNew`); cancelled, nothing is made. The playlists asked nothing before either, with the same
  risk. A new presentation goes into the open playlist, as from the "+" menu; there is no choice of playlist in the box. Test:
  `newThingsAskForTheirName` (presentation and playlist; library and folder were not run).
- F2: the map uses the layout the screen shows. Test: `networkApiControlsTheShow`.
