# Known gaps against docs/SPEC.md

Remove a line only when the feature works in the running app and has a check. Do not mark things done that are only stored.

## A. Slide rendering and editor
- [x] Text drawn: line spacing (multiple/exact/min/max), before/after, lists, tab stops, superscript/subscript, underline styles, small/title/start caps
- [ ] Text fills: gradient, cut-out, media; line background; text shadow blur
- [ ] Shapes: gradients with >2 stops, feather, shadow blur, background blur/invert, custom media scaling
- [x] Builds and reveal-by-line play in Show mode (preview + outputs), in/out, order, delays (3D effects such as cube and flip are approximated by scaling)
- [ ] Text animated by character, word or line (falls back to the build's own effect)
- [ ] Scrolling text and ticker motion
- [x] Chords drawn above text, transposed to the user key, as names, numbers, numerals or do-re-mi; set at the cursor in the editor; chord chart on stage (slide chords or an image)
- [ ] PDF chord charts (needs the Qt PDF module)
- [ ] Linked Text (timer, clock, slide text, group name...), object visibility conditions
- [x] Theme Editor, applying a theme to a presentation or slide (toolbar picker, slide menu), theme for new slides and presentations
- [ ] Copy/Paste Text Style, Paste and Match Style, presentation gradient background

## B. Media, live video and outputs
- [x] Live video inputs (Qt camera capture): bin list, layer, slide action, Clear Live Video (checked with the built-in test signal, never with a real camera)
- [x] Live video as a slide element (fill of a shape; runs only while its slide is on air)
- [x] Media inspector: in/out points, playback behaviour, rate, scaling, flip, effects, volume, end behaviour, cue transition
- [ ] Media inspector: per-channel audio routing (the backend plays the file's own mix)
- [x] Media bin: playlists, drag and drop import, foreground/background, video thumbnails
- [x] Video-to-video crossfade; missing transitions (page curl, ripple, mosaic, blur...), fade colour; UI for per-slide transition
- [x] Video fill in slide elements (poster in thumbnails and editor, plays on air; also in props and messages)
- [x] Look alternate theme; free-form mask editor; stage objects (capture status and colour, playback markers, auto-advance, timeline timecode)
- [ ] Playback markers of audio and announcements on stage; actions attached to a marker (kept, not run)
- [x] Capture to disk (QMediaRecorder), picture only
- [ ] Capture: sound, RTMP, ProRes/HAP, and capturing while the main window is minimized
- [x] Presentation timeline (record and play back), also for announcements
- [ ] Timeline chasing an incoming timecode (LTC/MTC)
- [ ] NDI/SDI/Syphon: need proprietary SDKs or hardware. Out of reach here; listed disabled, with the reason

## C. Workflow
- [x] Hot keys for slides, groups, playlists; Key Mappings window (menu commands, macros, props, timers, groups, clear groups)
- [x] Settings that are saved but have no effect (the ones without an engine behind them were removed)
- [ ] Action types with no handler (background, mediaBinPlaylist, multiScreen, communication/MIDI...), Action Palette
- [x] Timers colour triggers; Go To Next "After Action"; clear group "restart presentation"; props duration; audio loop-for-time, columns
- [x] Playlists: media items, hot keys, folder reload without restart
- [x] Bible: several translations per slide, theme, red-letter text, USFM
- [ ] Import: pptx images and backgrounds, .pro6 images/shapes/hot keys
- [x] Reflow keeps slides without text (a line "---")
- [ ] Print, Clean Up Media, collapsed sidebar, menu items without action (Help, Reveal in Library, Clear Announcements...)
- [ ] Network API (/v1 REST) and remote control
- [ ] README with Linux/macOS/Windows build steps; `file://` + path concatenation breaks on Windows (use QUrl::fromLocalFile)
- [x] End-to-end tests driving the real app on the fixtures (tests/test_e2e.cpp, ctest "e2e")

## Never verified
- Files written by Ambón opened in real ProPresenter
- Fullscreen outputs on real displays, moving transitions, audible sound
