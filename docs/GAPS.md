# Known gaps against docs/SPEC.md

Remove a line only when the feature works in the running app and has a check. Do not mark things done that are only stored.

## A. Slide rendering and editor
- [x] Text drawn: line spacing (multiple/exact/min/max), before/after, lists, tab stops, superscript/subscript, underline styles, small/title/start caps
- [x] Text fills: gradient, cut-out, media; line background; text shadow blur (one fill per text box, not per range; the inspector edits two gradient stops for text)
- [x] Shapes: gradients with >2 stops (stop list in the inspector), feather, shadow blur, background blur/invert, custom media scaling (background blur/invert sees only the slide's own objects, not the media layers under it)
- [x] Builds and reveal-by-line play in Show mode (preview + outputs), in/out, order, delays (3D effects such as cube and flip are approximated by scaling)
- [x] Text animated by character, word or line (Build In / Build Out ▸ Text): five kinds of our own; those of other files come out as the nearest by name. Not done: continued motion after the text has arrived, the winter set of 22.1
- [x] Scrolling text and ticker motion (speed unit guessed: rate 1.0 = 500 slide units/s)
- [x] Chords drawn above text, transposed to the user key, as names, numbers, numerals or do-re-mi; set at the cursor in the editor; chord chart on stage (slide chords or an image)
- [ ] PDF chord charts (needs the Qt PDF module)
- [x] Linked Text (timer, clock, slide text, group name...), object visibility conditions (RSS feeds and message text links are not filled)
- [x] Theme Editor, applying a theme to a presentation or slide (toolbar picker, slide menu), theme for new slides and presentations
- [x] Copy/Paste Text Style, Paste and Match Style, presentation gradient background

## B. Media, live video and outputs
- [x] Live video inputs (Qt camera capture): bin list, layer, slide action, Clear Live Video (checked with the built-in test signal, never with a real camera)
- [x] Live video as a slide element (fill of a shape; runs only while its slide is on air)
- [x] Media inspector: in/out points, playback behaviour, rate, scaling, flip, effects, volume, end behaviour, cue transition
- [x] Media inspector on Audio Bin tracks: in/out points, delay, rate, playback behaviour, fades, volume (tunes and sound effects)
- [x] Media inspector: waveform of audio tracks on the scrubber (a plain bar while it is read, or if the file cannot be read)
- [x] Media bin: several cues selected at once (menu, Delete, drag, inspector); drop-down of the lists with the outline closed
- [x] Audio bin: tracks and total time per playlist, stereo level meters (peaks; checked from the decoded buffers, not by ear)
- [ ] Media inspector: per-channel audio routing (the backend plays the file's own mix)
- [x] Media bin: playlists, drag and drop import, foreground/background, video thumbnails
- [x] Own addition: motion backgrounds drawn live (`src/shaders/backgrounds`, `Backgrounds`), kept as a PNG with the recipe in the text key `OpenPresenter-Background`; the fluid one is simulated, so two screens do not show exactly the same eddies
- [x] Video-to-video crossfade; missing transitions (page curl, ripple, mosaic, blur...), fade colour; UI for per-slide transition
- [x] Video fill in slide elements (poster in thumbnails and editor, plays on air; also in props and messages)
- [x] Look alternate theme; free-form mask editor; stage objects (capture status and colour, playback markers, auto-advance, timeline timecode)
- [x] Actions attached to a playback marker run when the video passes it (marker Actions… in the media inspector)
- [ ] Playback markers of audio and announcements on stage (no audio cue has markers to edit yet)
- [x] Capture to disk (QMediaRecorder), with the sound of the Media and Audio layers (AAC; checked by recording a tone in the tests, not by listening)
- [ ] Capture: RTMP, ProRes/HAP, sound of videos inside slides, and capturing while the main window is minimized
- [x] Presentation timeline (record and play back), also for announcements
- [ ] Timeline chasing an incoming timecode (LTC/MTC)
- [ ] NDI/SDI/Syphon: need proprietary SDKs or hardware. Out of reach here; listed disabled, with the reason
- [ ] Web objects are kept in the document but not drawn (needs Qt WebEngine)

## C. Workflow
- [x] Hot keys for slides, groups, playlists; Key Mappings window (menu commands, macros, props, timers, groups, clear groups)
- [x] Settings that are saved but have no effect (the ones without an engine behind them were removed)
- [x] Action types with no handler (background, mediaBinPlaylist, multiScreen, communication/MIDI...), Action Palette. Audio Input, Background, Multi Screen and External Presentation actions are kept in files but marked "(not supported)"; MIDI out is Linux only and never tried on hardware
- [x] Timers colour triggers; format of the hours, minutes, seconds and milliseconds of a timer on a slide, a stage layout or in a message; Go To Next "After Action"; clear group "restart presentation"; props duration; audio loop-for-time, columns
- [x] Playlists: media items, hot keys, folder reload without restart, Continuous Playlist, header settings and Trigger
- [x] Selecting several slides, slide number + Enter, Quick Edit window
- [ ] Quick Edit (and on-canvas editing) draws text without its stroke, gradient or shadow while typing; they are kept when saving
- [x] Bible: several translations per slide, theme, red-letter text, USFM
- [x] Import: pptx images and backgrounds, .pro6 images/shapes/hot keys (checked by test_library only)
- [x] Import: pptx speaker notes, filled or outlined shapes in their order, slide transitions (test_library, and one file saved by LibreOffice; none from PowerPoint). Shapes that come near only: snipped, bevelled and plaque rectangles (rectangle), other rounded ones (rounded rectangle), stars and the double arrow (our proportions). Gradients and patterns keep their first colour. Transitions: cut, fade, fade through black, push, wipe, cover, uncover, circle, flip, cube, doors, ripple; for another one its fallback in the file, else the global transition
- [x] Import: pptx lines and connectors (elbows and curves with one bend; the others come straight), freeforms, and arrows, chevron, home plate, hexagon, pentagon, parallelogram and trapezoid with their adjustments (test_library; no file from PowerPoint)
- [ ] Import: pptx arrowheads and dashes of lines, freeforms with arcs or formulas, the other preset shapes, shapes of layouts and masters, tables as tables (they come as text), charts, animations (builds), rotation of groups
- [x] Import of ProPresenter 22 workspaces (SQLite + Loro): presentations, themes, playlists, media, groups, labels, macros, props, timers, messages, stage layouts, clear groups. Written from public notes (Presenter Garage) and checked only with a synthetic workspace made with the same Loro library (tests/test_pp22.cpp, e2e). Assumed, not documented: props nest in their collections as macros do. Not imported: screens, looks, masks, key mappings, calendar, test patterns, Bibles and other settings
- [x] Import from ProPresenter 6 (File ▸ Import ▸ ProPresenter 6…, or a .pro6pl/.pro6plx with Import ▸ File…): documents, playlists with folders, headers, order and arrangements, media of the playlists, media files that came along. **No real playlist was available**: checked only with files that the tests write (test_library, e2e)
  - The format is not published. It was learnt from code: python-propresenter by featherbear (MIT, `pro6pl.py`: elements, attributes, node types 0 root, 2 folder, 3 playlist, percent-encoded paths), pp6create by alexw8888 (`generate_pp6_playlist.py`: the .pro6plx is a zip of a folder with data.pro6pl, documents and media; paths not encoded), reflectworship by citychurchbris (reads `Default.pro6pl`, type 3, `array/RVDocumentCue`), propresenter-local-sync-tool by featherbear (folders `PlaylistData`, `__Documents`, `__Playlist_Data`, `__Media`)
  - Assumed: a header's colour is "r g b a" as elsewhere in the .pro6 files (python-propresenter writes HSL there); a node of another type is a folder if it has nodes in it; media items play as backgrounds with our defaults (their `behavior` is not understood); several .pro6pl files become a folder each
  - All documents go into the open library, also those of several ProPresenter 6 libraries. A playlist on its own links what the library has by name, then brings the documents next to it; the paths in it are never opened
  - `Props.pro6`, `Mask.pro6`, `Media.pro6pl` and `Audio.pro6pl` next to a `Preferences` folder are left out
- [ ] ProPresenter 6: groups and labels (only the name of their file is public, `LabelsPreferences.pro6pref`, not what is in it), stage layouts, props, timers of headers, following a folder, templates, settings; .pro5pl playlists
- [ ] Writing ProPresenter 22 workspaces
- [x] Reflow keeps slides without text (a line "---")
- [x] Print (PDF, printed from the system viewer), Clean Up Media (lists, asks, moves to trash), collapsed sidebar, menu items without action; Copy/Paste Text Style, Paste and Match Style
- [x] Network API (/v1 REST) and a web control page; off by default, 127.0.0.1 unless LAN access + password, commands need X-OpenPresenter-Request. Not done: TCP/IP API, chunked streams, thumbnails, Remote/Stage App protocols, Network Link
- [x] README with build steps; CI builds and tests on Linux, Windows and macOS (Apple silicon); no `"file://" + path` left
- [x] End-to-end tests driving the real app on the fixtures (tests/test_e2e.cpp, ctest "e2e")

## Never verified
- A real ProPresenter 6 playlist (.pro6pl, .pro6plx) or library folder
- A real ProPresenter 22 workspace (none was available), from Windows or macOS; its import on Windows
- Files written by OpenPresenter opened in real ProPresenter
- Fullscreen outputs on real displays, moving transitions, audible sound
