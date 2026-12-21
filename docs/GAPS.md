# Known gaps against docs/SPEC.md

Remove a line only when the feature works in the running app and has a check. Do not mark things done that are only stored.

## A. Slide rendering and editor
- [ ] Text drawn: line spacing (multiple/exact/min/max), before/after, lists, tab stops, superscript/subscript, underline styles, small/title/start caps
- [ ] Text fills: gradient, cut-out, media; line background; text shadow blur
- [ ] Shapes: gradients with >2 stops, feather, shadow blur, background blur/invert, custom media scaling
- [ ] Builds and reveal-by-line play in Show mode (preview + outputs), in/out, order, delays
- [ ] Scrolling text and ticker motion
- [ ] Chords drawn above text; chord chart on stage; transpose/key/Nashville
- [ ] Linked Text (timer, clock, slide text, group name...), object visibility conditions
- [ ] Theme Editor and applying a theme to slides (toolbar Theme button), theme for new slides
- [ ] Copy/Paste Text Style, Paste and Match Style, presentation gradient background

## B. Media, live video and outputs
- [ ] Live video inputs (Qt camera capture): bin list, layer, slide element, Clear Live Video
- [ ] Media inspector: in/out points, playback behaviour, rate, scaling, flip, effects, volume, end behaviour, cue transition
- [ ] Media bin: playlists, drag and drop import, foreground/background, video thumbnails
- [ ] Video-to-video crossfade; missing transitions (page curl, ripple, mosaic, blur...), fade colour; UI for per-slide transition
- [ ] Video fill in slide elements
- [ ] Look alternate theme; free-form mask editor; stage objects now placeholders (capture, playback markers, auto-advance)
- [ ] Capture to disk (QMediaRecorder); RTMP only if Qt/FFmpeg allow it without new dependencies
- [ ] Presentation timeline (record and play back); announcements timeline and transport
- [ ] NDI/SDI/Syphon: need proprietary SDKs or hardware. Out of reach here; keep the UI honest (disabled, with reason)

## C. Workflow
- [ ] Hot keys for slides, groups, macros, props, clear groups; Key Mappings window
- [ ] Settings that are saved but have no effect
- [ ] Action types with no handler (background, mediaBinPlaylist, multiScreen, communication/MIDI...), Action Palette
- [ ] Timers colour triggers; Go To Next "After Action"; clear group "restart presentation"; props duration; audio loop-for-time, columns
- [ ] Playlists: media items, hot keys, folder reload without restart
- [ ] Bible: several translations per slide, theme, red-letter text, USFM
- [ ] Import: pptx images and backgrounds, .pro6 images/shapes/hot keys
- [ ] Reflow keeps empty slides inside a group
- [ ] Print, Clean Up Media, collapsed sidebar, menu items without action (Help, Reveal in Library, Clear Announcements...)
- [ ] Network API (/v1 REST) and remote control
- [ ] README with Linux/macOS/Windows build steps; `file://` + path concatenation breaks on Windows (use QUrl::fromLocalFile)
- [ ] End-to-end tests driving the real app on the fixtures

## Never verified
- Files written by Ambón opened in real ProPresenter
- Fullscreen outputs on real displays, moving transitions, audible sound
