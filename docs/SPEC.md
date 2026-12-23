# OpenPresenter — Functional & UI Specification

Target parity: **ProPresenter 22.x** (Renewed Vision). Latest builds at time of writing:
22 (Nov 5 2026), 22.0.1 (Nov 12), 22.1 (Dec 1), 22.2 beta (Dec 17 2026).
Spec date: 2026-12-20.

OpenPresenter is an original Qt 6 / QML application. It must match ProPresenter's workflow, layout,
behaviour, shortcuts and file formats. It must NOT use the ProPresenter name, logo, icon artwork,
the Renewed Vision brand, or any bundled ProContent / Bright Side theme assets. Every icon is drawn
from scratch (we describe the glyph so our icon set can mimic the meaning, not the pixels).

## 0. How to read this document

### 0.1 Confidence tags

Every non-obvious statement carries one of these tags:

| Tag | Meaning |
|-----|---------|
| **[KB]** | Stated in an official Renewed Vision support article (support.renewedvision.com, 242 articles pulled 2026-12-20). |
| **[RV]** | Stated in other official Renewed Vision material (renewedvision.com blog/guides). |
| **[RN]** | Stated in the official release notes (renewedvision.com/propresenter/release-notes). |
| **[PROTO]** | Derived from the ProPresenter 7 protobuf schema in `proto/` (greyshirtguy, MIT). These are the field names/enums the real app serialises, so they are authoritative for options that exist. |
| **[FIX]** | Verified by decoding our own fixtures in `tests/fixtures/pro7/*.pro` with `protoc --decode=rv.data.Presentation`. |
| **[INF]** | Inferred from long-standing ProPresenter 7 behaviour, screenshots described in tutorials, or community knowledge. Probably right; verify against a real install before freezing. |
| **[EST]** | Estimate (pixel sizes, hex colours). No official source exists. Tune visually. |

### 0.2 Terminology (use these exact words in the UI)

| Term | Meaning |
|------|---------|
| Workspace | Container for all data (libraries, playlists, screens, looks, media). Local or Cloud (v22). |
| Library | Folder of presentations (`.pro` files). Multiple libraries allowed. |
| Presentation | Document of slides (cues), groups, arrangements, timeline. |
| Slide / Cue | One triggerable item. A slide is a cue whose action list contains a "Presentation Slide" action. |
| Group | Named, coloured section of slides (Verse 1, Chorus...). |
| Arrangement | Ordered list of groups (repeats allowed). Default arrangement is "Master". |
| Label | Coloured tag on a single slide (independent of group). |
| Playlist | Ordered list of items (presentations, media cues, headers, placeholders, stream items, Planning Center items). |
| Action | Something a cue/macro/marker does (media, clear, timer, look, macro, MIDI...). |
| Theme / Template | Slide templates used to restyle text (formerly "Templates"). |
| Screen | Rendered canvas (Audience or Stage). Output = physical/virtual destination. |
| Look | Per-audience-screen layer visibility + alternate theme + mask. |
| Prop | Saved overlay slide on the Props layer. |
| Message | Templated overlay text with tokens on the Messages layer. |
| Mask | Shape that hides/cuts areas of the output (top layer). |
| Macro | Named bundle of actions. |
| Clear Group | Named set of layers cleared by one button. |
| Show Controls | Bottom-right tabbed panel: Audio, Stage, Timers, Messages, Props, Macros. |

---

## 1. Main window layout (Show mode)

### 1.1 Region map

Reference window 1920×1080 (macOS full screen; Windows adds a native menu bar row) **[EST sizes]**.

```
+--------------------------------------------------------------------------------------------+
| TOOLBAR (52 px)  Search Text Theme | Show Edit Reflow Bible More▾ | ProContent Media Looks |
|                  Live | Audience Stage | Notifications | Status                            |
+-------------------+--------------------------------------------------+---------------------+
| LIBRARY OUTLINE   | PRESENTATION HEADER (34 px)                      | PREVIEW (16:9)      |
| (libraries,       +--------------------------------------------------+  ~340×191           |
|  playlists)       |                                                  | screen dropdown ▾   |
| ~240 px wide      |   SLIDE VIEW (Grid / Table / Easy)               +---------------------+
|                   |                                                  | CLEAR ROW           |
+-------------------+                                                  | [X] Au Ms Pr An Sl Md LV|
| PLAYLIST /        |                                                  +---------------------+
| DETAIL VIEW       |                                                  | TRANSPORT           |
| (items of the     +--------------------------------------------------+---------------------+
|  selected         | SLIDE VIEW FOOTER (30 px): +  ◆slide transition  | SHOW CONTROLS       |
|  library or       |  (◆media transition)      [▦][≡][T] (…) ——o——    | tabs:Au St Ti Ms Pr M|
|  playlist)        +--------------------------------------------------+                     |
|                   | MEDIA BIN (optional, ~300 px tall, spans left+   |  (Audio bin /       |
|                   |  centre columns): outline | content grid         |   Stage / Timers /  |
|                   |  footer: + ◆media transition [filter] [▦][≡] —o— |   Messages / Props /|
+-------------------+--------------------------------------------------+   Macros content)   |
                                                                       +---------------------+
```

Diagram abbreviations: clear row = [X] Clear Group, Au Audio, Ms Messages, Pr Props, An Announcements,
Sl Slide, Md Media, LV Live Video. Show-controls tabs = Au Audio, St Stage, Ti Timers, Ms Messages,
Pr Props, M Macros. [▦][≡][T] = Grid / Table / Easy view buttons; ◆ = transition buttons.

Notes:
- **[KB]** Libraries & playlists on the left (outline on top, detail list below). Slides centre.
  Media Bin and ProContent appear in the bottom section when open. Preview is on the right.
  Show Controls sit bottom-right, below the preview/clear/transport stack.
- **[KB]** "The Media Bin is located in the lower-left corner" — it occupies the bottom of the left
  and centre columns; the right column (preview + show controls) runs full height.
- **[INF]** All splitters are draggable; sizes persist per workspace/window. The left outline and the
  Media Bin outline are collapsible (when collapsed they show a navigation drop-down instead) **[KB]**.
- **[EST]** Default proportions at 1920 wide: left 240, right 340, centre fills. Media Bin height ≈ 30%
  of the area under the toolbar. Minimum window 1280×720; below ~1440 wide the right column
  shrinks to 300 and toolbar labels hide (icons only) **[INF]**.

### 1.2 Toolbar (left → right) [KB, current article]

Toolbar height ≈ 52 px [EST]; icon above a small label (label 10–11 px) [INF]. Fixed layout
(not customisable) [KB].

| # | Item | Behaviour |
|---|------|-----------|
| 1 | **Search** (magnifier) | Opens Quick Search window: Libraries / SongSelect / MultiTracks sources (SongSelect & MultiTracks only with House of Worship integrations on). Shortcut ⌘F / Ctrl+F. |
| 2 | **Text** ("Aa"/T glyph) | Popover to quickly set font, size, alignment, stroke, shadow for the **selected slides** without opening the editor. |
| 3 | **Theme** (palette/brush glyph) | Popover theme picker: list of themes → theme slides (thumbnails); "+" new theme, pen icon edit theme; image icon toggles "apply media actions" when applying [KB]. Right-click a theme: Rename Theme / Delete Theme [KB]. |
| 4 | **Mode segmented control**: **Show**, **Edit**, **Reflow**, **Bible**, **More ▾** | More ▾ menu: Stage Editor, Theme Editor, CCLI Editor, Props Editor, Masks Editor [KB]. Bible hidden when House of Worship integrations off [KB]. |
| 5 | **ProContent** | Toggles ProContent inside the Media Bin (opens bin if closed; navigates to ProContent if bin shows a playlist; closes bin if ProContent already shown) [KB]. OpenPresenter: same three-state toggle on a local **Content** folder (`<workspace>/Content`) shown in the Media Bin; click shows/plays a file, double-click adds it to the current media playlist. |
| 6 | **Media** | Show/hide Media Bin. ⌃V (mac) / Ctrl+Shift+V (win) [KB]. |
| 7 | **Looks** (disguise glyph: round glasses over a moustache, our own line drawing; the eye glyph is kept for visibility toggles) | Popover: list of Look presets, current one checked, click = make live; "Edit Looks…" [KB/INF]. |
| 8 | **Live** | Start/stop capture (record/stream); opens Capture Settings. Indicator colours: green ok, yellow dropping frames, red lost/stopped [KB]. |
| 9 | **Audience** / **Stage** toggles | Turn system-display audience / stage screens on/off. Status dot above (green = on). SDI, NDI, Syphon outputs are always on and unaffected [KB]. ⌘1 / ⌘2. |
| 10 | **Notifications** (bell) | Feed of account notifications & product updates [KB]. OpenPresenter: feed of the app's own problems (missing media, missing playlist presentations, failed imports, capture, video input and network errors), red dot while unread, Clear. |
| 11 | **Status** | Active account (click → Account settings), active workspace + workspace switcher, Cloud sync progress, Media Manager pause/restart [KB]. |

The legacy "Store" button is hidden with HoW integrations off [KB]; not needed in OpenPresenter.

### 1.3 Library & Playlist sidebar (left)

**Outline view (top)** [KB/INF]:
- Header row: "Library" label, "+" button. "+" menu [KB/INF]: New Presentation…, New Library,
  New Playlist, New Playlist Folder, New Playlist from Template, Planning Center Service (HoW),
  Import… .
- Section "Libraries": each library row (book/folder glyph + name). Selected row highlight.
- Section "Playlists": tree of playlists and playlist folders (disclosure triangles). Planning
  Center playlists use a blue Planning-Center-style badge [KB]; OpenPresenter: blue "calendar-check" glyph.
- Right-click library: Rename, Delete, Reveal in Finder/Explorer, Export… [INF].
- Right-click playlist: Rename, Duplicate, Delete, Save as Playlist Template [KB], Convert to
  Standard Playlist (PCO only) [KB], Export to ProDisplay (v22) [KB], Export… , Hot Key [INF].
- Collapsible; when collapsed, replaced by a drop-down navigator [KB].

**Detail view (below)**: list of items in the selected library or playlist [KB].
- Library selected: alphabetical list of presentations; columns (toggle via header right-click)
  Name, Category, Last Used, Modified, Arrangement [INF]. Filter field at bottom [INF].
- Playlist selected: ordered items, drag to reorder. Item rows:
  - Presentation: doc glyph + name + arrangement name (if not Master) [KB] + destination badge
    (green target when targeting Announcements) [KB].
  - Header: bold name, coloured background strip (header colour) [KB].
  - Media cue: thumbnail + name. Audio cue: note glyph.
  - Placeholder: dashed outline row "Placeholder" [INF].
  - Planning Center item: unlinked items show a distinct "unlinked" glyph [KB].
  - Video/Audio Stream item (v22) [KB].
  - Hidden PCO items collapse into a footer row "N Additional Hidden Item(s)" [KB].
  - Live item: speaker/arrow "now playing" indicator at left [INF].
- "+" at playlist pane bottom: New Header, New Placeholder, Add Presentation…, Add Media…,
  New Video Stream Item, New Audio Stream Item [KB/INF].
- Right-click presentation (library or playlist): Add to ▸ <playlists> [KB], Arrangement ▸ list [KB],
  Rename, Duplicate, Delete/Remove from Playlist, Reveal in Library (⌥⌘L), Destination ▸
  Presentation/Announcements [KB/INF], Export… . In a library, Arrangement ▸ sets the presentation's own
  selected arrangement; in a playlist it sets the item's.
- Right-click header: Rename (in place: identity, colour and actions are kept), Color…, Remove from
  Playlist. Placeholders can be renamed the same way.
- Drag presentations from library/search onto a playlist name (appends) or hover-spring-open the
  playlist and drop at position [KB]. ⌘Enter / Ctrl+Enter in Quick Search adds selection to the
  selected playlist [KB].

### 1.4 Presentation header (top of slide view) [KB/INF]

Left → right:
1. Presentation title (Planning Center linked items show two lines: PCO item name above,
   presentation name below, plus "Unlink") [KB].
2. Arrangement indicator: name of active arrangement shown right of title when not Master [KB].
3. Yellow warning triangle when presentation size ≠ any configured screen size; click → pick a
   matching resolution [KB].
4. Right-aligned icon buttons: **Destination** (target glyph; menu: Presentation / Announcements;
   turns green for Announcements) [KB]; **Transition** (opens Advanced Transitions for presentation
   level) [KB]; **Arrangements** (opens arrangement strip: dropdown "Master ▾" → New Arrangement,
   arrangement list, Arrangement Manager…; group tokens drag area) [KB]; **Timeline** (opens timeline
   editor) [KB]; Bible presentations add **Previous Verse / Next Verse** buttons [KB]; Headers show a
   gear for header settings [KB].

**Playlist header bar**: a playlist header is a bar in its own colour in the slide view, with its name, a
**Trigger** button when it has actions, and the gear. Gear popover: name, colour, timer, timer action
(Start / Stop / Reset…), and a timer configuration to set when it runs [KB]. Stored in `Header.color` and
`Header.actions`; actions the popover does not edit are listed, kept in the file, and run if supported.

### 1.5 Slide view (centre)

Three view modes, chosen at the footer right [KB]:

| Mode | Footer glyph | Description |
|------|--------------|-------------|
| **Grid** | four-square grid | Rows of true-render thumbnails. Click = go live. |
| **Table** | four horizontal lines | One column: thumbnail + slide text to the right + slide notes; group label header row; group colour bar down the left edge. |
| **Easy** | large capital "T" | Thumbnails re-rendered with operator-chosen font/size/colour (does not affect output). Option to show media actions. Hold **~** (tilde) in Grid view to preview Easy view temporarily. |

"…" (three-dot) options popover per mode [KB]:
- Grid: Slides by Group (one row per group), Thumbnail Background Color.
- Table: Slides by Group, Thumbnail Background Color, Table Background Color, text Font, Size,
  Color, Style, Alignment, Truncate (Beginning / Middle / End).
- Easy: same text options as Table (applied on the thumbnail), Show Media Actions toggle.
- v21.3 added these view options to the View menu with key-mappable commands [RN].
Size slider at far right of the footer resizes thumbnails [KB]. Range ≈ 2–12 columns [EST].

**Continuous Playlist** (View menu, on by default) [KB]: with a playlist selected, the slide view is one
list with a section per item (presentations with their own header buttons and arrangement, header bars,
placeholders, media). Selecting an item in the sidebar, or ↑/↓, scrolls to its section; Next past the last
slide goes on with the next item. When a presentation is in the playlist twice, only the live occurrence is
marked. Off, or with a library selected: only the selected presentation.

**Selecting slides** [KB]: Ctrl/⌘+click toggles a slide, Shift+click selects a range, Ctrl/⌘+A selects all,
Ctrl/⌘+Shift+D selects none. None of these triggers a slide; a plain click does. Right-clicking a selected
slide keeps the selection. Slide menu commands and the Text and Theme popovers act on the whole selection,
as one undo step.

**Slide thumbnail anatomy** [INF/EST]:
```
+----------------------------------+
|                                  |  rendered slide (exact output in Grid)
|            (16:9)                |  top-right overlays: warning ⚠ (missing media /
|                                  |  text overflow) [KB], hot-key letter badge
+----------------------------------+
| 3  Chorus             ♪ ⏱ ▶ [M] |  label bar: filled with group colour (or label colour)
+----------------------------------+  index, group/label name, action icons, GTN timer
```
- Label bar height ≈ 20 px, font 11 px bold white (black text on light colours) [EST].
- **Live slide**: thick orange outline (≈3 px, #F5A623) [INF/EST].
- **Selected (not live)**: thin light outline (#FFFFFF at 60% or accent blue #3D8EF7) [EST].
- Announcement-layer live slide: green indicator instead of orange [KB].
- Disabled slide: 40% opacity; skipped by auto-advance/loops but still clickable [KB].
- Action icons: media (image), audio (note), video input (camera), macro ([M]), timer (clock),
  clear (eraser/X), prop (layers), message (bubble), stage (monitor), look (eye/target),
  MIDI/communication (plug), mask, slide destination (stage), capture (record dot) [INF].
- Go To Next timer: small clock + seconds at the bottom-right; loop-to-first indicator arrow [KB/INF].
- Media-only cues (media dragged between slides) render as media thumbnails without text [KB]. OpenPresenter saves them as an
  empty slide with a Foreground media action; every slide with a picture or video shows it in its thumbnail.
- A macro's icon takes the macro's colour [KB, "Volunteer Operator's Guide" video]; its own glyph, one icon per macro and the
  black or white backing are OpenPresenter's choice.

**Slide view footer** (left → right) [KB/INF]: "+" (new slide / add cue menu), global **slide
transition** button (orange icon + name/duration), global **media transition** button (purple icon;
only here when Media Bin is closed) [KB], spacer, slide number being typed (§5.1) or number of selected
slides (OpenPresenter), view-mode buttons, "…", size slider.

**Slide context menu** (right-click) [KB/INF]:
Edit Slide; Cut / Copy / Paste / Duplicate / Delete; Group ▸ (existing groups, Other…, New Group);
Label ▸ (labels list, Edit Labels…); Add Action ▸ (category ▸ type ▸ which macro, prop, timer…; types that
need a form open the action editor) [KB; the grouping is INF]; Edit Action ▸ / Remove Action ▸ (the slide's
actions, Remove All) [KB], all on the whole selection; Theme ▸ (apply theme slide to selection) [KB]; Transition… (slide-level) [KB];
Go to Next Timer… [KB]; Hot Key ▸ [INF]; Enable / Disable Slide [KB]; Copy Text; Quick Edit…
[KB]; Inspector (for media cues) [KB].

**Quick Edit…** [KB]: a floating window with the slide's texts, editable with their formatting kept. Opening
it never triggers the slide; closing it saves (one undo step) and updates the outputs if the slide is live.
Keys typed there do not reach the Show mode shortcuts.

Drag & drop onto the slide view: a file dropped on a slide becomes its Background; dropped between slides, or on
the empty area, it becomes a slide of its own as Foreground [KB "Backgrounds and Foregrounds", known from search
results only]. A Media Bin cue keeps its own layer on a slide and becomes Foreground between slides; several files
make one slide each, also when dropped on a slide (OpenPresenter). A macro dropped on a slide adds its action with
the target set [KB]; the same for prop, timer, message and stage layout is a reading of that [INF]. Dropped on a selected slide
they go to the whole selection. Slides themselves are dragged with the mouse to another place in their presentation (no source; OpenPresenter): the
selection goes along, slides join the group they are dropped in, and a whole group dropped beside another stays a group, moved in the song or,
when an arrangement is in view, in that arrangement only. One undo step; a finger scrolls instead. Not done: look, audio, media playlist and audio playlist drags.

### 1.6 Right column: Preview, Clear, Transport

**Preview** [KB]: live render of one screen (16:9 letterboxed). Drop-down below it selects which
Audience/Stage screen to view (disabled screens are not listed) [KB]; same menu has **New Windowed
Output ▸ <screen>** (v18+) [KB]. Capture indicator (dot + elapsed time) appears top-right of the
preview while recording/streaming [KB].

**Clear row** (directly under preview) [KB], left → right:
1. **Clear Group button** (wide, "X" glyph, label "Clear All" by default, tint red). Clears the
   layers in the chosen clear group. Right-click → Configure Clear Groups… [KB]. Additional user clear
   groups appear here as extra icon buttons with their icon + tint [KB].
2. Individual layer clear buttons, same order as the layer stack top→bottom [KB]:
   **Audio** (speaker/note) · **Messages** (speech bubble) · **Props** (stacked layers) ·
   **Announcements** (megaphone) · **Slide** (text box "T") · **Media** (picture/film frame) ·
   **Live Video** (video camera).
   - Inactive layer: icon #6E6E6E [EST]. Active (layer has content): icon bright #F2F2F2 with a
     coloured underline/dot in the layer colour [INF/EST]. Hover tooltip "Clear <Layer> (F-key)".
   - Shortcuts: F1 All, F2 Slide, F3 Media, F4 Props, F5 Audio, F6 Messages, F7 Announcements [KB].
   - v21.4 and earlier had a "Clear to Logo" button here; **removed in v22** (use prop + macro) [KB].
     OpenPresenter: do NOT implement Clear to Logo (match v22).

**Transport** (under clear row) [KB]:
- Layer selector (tabs or drop-down): **Presentation** (slide/media layer), **Announcements**,
  **Audio** [KB].
- Controls: go-to-beginning, −15 s, Play/Pause, +15 s, Go to End (right-click to set offset
  −0, −10, −30, −60, −90 s) [KB]; scrub bar with playback-marker ticks in marker colours and a
  Markers menu (jump + fire marker actions) [KB]; elapsed / remaining time; media name.
- Auto-advance (Go To Next) countdown display when a timed slide is live [INF].
- Red **"Stage Only"** indicator when Slide Destination = Stage; click it to revert [KB].

### 1.7 Show Controls (bottom right) [KB]

Tab strip of icon buttons; order is user-rearrangeable by ⌘/Ctrl-dragging [KB]. Default order:

| Tab | Glyph | Content |
|-----|-------|---------|
| **Audio** | music note | Audio Bin: playlists (left/collapsible), tracks list, playback behaviour, type (Tune vs Sound Effect). |
| **Stage** | monitor | Per stage screen: layout picker; Stage Message field with Show/Hide and flash. |
| **Timers** | clock | Timer list with type, duration, overrun, reset, Start/Stop. |
| **Messages** | speech bubble | Message list (left) + editor (Edit button), tokens, theme, dismiss behaviour, Show/Hide. |
| **Props** | stacked layers | Prop grid; click toggles show/hide; "+" new; collections. |
| **Macros** | [M] | Macro grid/table; collections; "+" new. |

Each tab has a "+" at top right to add an item [KB]. Detailed behaviour in §4.

### 1.8 Media Bin (bottom of left+centre) [KB]

- **Outline** (left, collapsible, toggle icon next to "Media" label): ProContent, **Video Inputs**
  (dedicated playlist of inputs), user media playlists, playlist folders, smart playlists [KB].
- **Content view**: grid of media cue thumbnails (or list view). Video cues show duration; live cue
  highlighted; missing media shows grey thumbnail / "?" [KB].
- **Selection**: Ctrl/Shift-click selects several cues without triggering, Ctrl+A selects all; plain click
  triggers [KB says several can be selected; the keys are INF]. Menu, Delete, drag and Inspector act on them.
- **Footer**: with the outline closed, a drop-down names the current list and opens the others [KB]; "+" (New Playlist, New Playlist Folder, New Smart Playlist, Import Media… [KB]);
  **global media transition** (purple icon + duration) [KB]; **filter field** (filters by name) [KB];
  grid/list toggle; thumbnail size slider [KB].
- Right-click media cue: Inspector…, Scaling ▸ (Fit / Fill / Stretch / Scale + Blur) [KB],
  Foreground/Background ▸ (layer type), Rename, Delete, Reveal, Add to playlist [INF].
- Click a cue = trigger it on the Media layer (Background or Foreground per cue setting).
- ⌘→ / ⌘← (Alt+→/← on Windows): Next / Previous Background (next/prev cue in the active media
  playlist) [KB].

### 1.9 Dark theme — colours & typography [EST unless noted]

There is no published palette. Values below match the look of ProPresenter 7–22 screenshots.
Define them as QML singletons so they can be tuned.

**OpenPresenter keeps the arrangement, not these colours.** Its own look is in `src/qml/Theme.qml`: each panel is a sheet
(#1D1D1D) on a darker ground (#101010), 8 px apart (`SplitBar`, `SheetEdge`); what is pressed has right angles and no
border, gradient or shadow; one light colour (#DCDAD5) marks the chosen song and the main button, other selections are
grey; orange, purple and green keep the meanings below. The two footers over a list are glass (`GlassBar`): the list runs
under them and keeps that height free after its last row. Group colours are a tick beside the name.

| Token | Hex | Use |
|-------|-----|-----|
| `bg.window` | #1B1B1C | Deepest background (slide view canvas, media grid) |
| `bg.panel` | #232325 | Sidebars, inspector, show controls |
| `bg.panelAlt` | #2A2A2D | Alternating rows, headers |
| `bg.toolbar` | #2E2E30 | Toolbar, presentation header, footers |
| `bg.control` | #3A3A3D | Buttons, text fields, segmented control (idle) |
| `bg.controlHover` | #45454A | Hover |
| `bg.controlPressed` | #505055 | Pressed / segmented selected |
| `line.separator` | #111112 | 1 px splitters (dark) |
| `line.highlight` | #3C3C40 | 1 px top highlight on panels |
| `text.primary` | #E8E8EA | Main text |
| `text.secondary` | #A0A0A6 | Labels, metadata |
| `text.disabled` | #66666B | Disabled |
| `accent.live` | #F5A623 | Live slide outline, slide-transition icon ("orange") [KB says orange] |
| `accent.media` | #9B6BDF | Media transition icon ("purple") [KB says purple] |
| `accent.announce` | #3CC46A | Announcement destination / live (green) [KB says green] |
| `accent.select` | #3D8EF7 | Selection in lists, focus ring |
| `accent.clearAll` | #E5484D | Clear All button tint, Stage Only indicator (red) |
| `status.on` | #34C759 | Screen on dot, capture OK |
| `status.warn` | #FFCC00 | Warning triangles, capture dropping frames (yellow) [KB] |
| `status.err` | #FF3B30 | Capture lost (red) [KB] |
| `pco.blue` | #2F80ED | Planning Center badges |

Typography: platform UI font (SF Pro Text on macOS, Segoe UI Variable on Windows, Inter/Noto Sans
on Linux). Sizes: body 12 px, list rows 12 px (row height 22 px), section headers 11 px semibold
uppercase-ish with 0.3 px tracking, toolbar labels 10 px, slide label bar 11 px bold, inspector
field labels 11 px secondary, window titles 13 px semibold. Corner radius: buttons 5 px, popovers
8 px, thumbnails 3 px. Popovers have a 1 px #000 40% border + soft shadow.

Group colour samples from real files [FIX]: Verse 1 #3E90DF, Verse 2 #5164E1, Verse 3 #3B41E1,
Verse 4 #171A9A, Tag #CC2929. Default group list (Groups settings) [INF]: Blank, Bridge, Chorus,
Ending, Instrumental, Intro, Outro, Pre-Chorus, Tag, Vamp, Verse; user can add/edit colours and
hot keys.

---

## 2. Menu bar

Shortcuts marked **[KB]** come from the official "Keyboard Shortcuts in ProPresenter" article
(updated 2026-10-09). Items without a shortcut are [INF] unless tagged. Format: macOS / Windows.
On Windows the "ProPresenter" application menu items live under File/Edit/Help.

### 2.1 Application menu ("OpenPresenter" on macOS)

| Item | Shortcut |
|------|----------|
| About OpenPresenter | — |
| Check for Updates… | — |
| Settings… | ⌘, / Ctrl+, [KB] |
| Key Mappings… (Windows: Edit ▸ Key Mappings) | — [KB] |
| Services ▸ (macOS) | — |
| Hide OpenPresenter | ⌘H / n/a [KB] |
| Hide Others | ⌥⌘H / n/a [KB] |
| Show All | — |
| Quit OpenPresenter | ⌘Q / Ctrl+Q [KB] |

### 2.2 File

| Item | Shortcut |
|------|----------|
| New Presentation… | ⌘N / Ctrl+N [KB] |
| New Library | — |
| New Playlist | — [KB mentions File ▸ New Playlist] |
| New Playlist from Template ▸ | — [KB] |
| New Playlist Folder | — |
| Planning Center Service… (HoW) | — |
| Import ▸ File… | ⇧⌘I / Ctrl+Shift+I [KB] |
| Import ▸ PowerPoint… (v21 importer; v22.2 option "import backgrounds") | — [RN] |
| Import ▸ Keynote… (macOS) | — [INF] |
| Import ▸ SongSelect… / MultiTracks… (HoW) | — [INF] |
| Import ▸ Amazing curriculum (v22) | — [RN] |
| Export ▸ Presentation… / Playlist… / Library… / Bundle… | — [INF] |
| Export ▸ to ProDisplay (v22) | — [RN] |
| Workspaces ▸ (switch, Create New Workspace, Convert to Cloud) | — [KB/INF] |
| Print… | ⌘P / Ctrl+P [KB] |
| Close Window | ⌘W / Ctrl+W [INF] |

### 2.3 Edit

| Item | Shortcut |
|------|----------|
| Undo | ⌘Z / Ctrl+Z [KB] |
| Redo | ⇧⌘Z / Ctrl+Y [KB] |
| Cut | ⌘X / Ctrl+X [KB] |
| Copy | ⌘C / Ctrl+C [KB] |
| Copy Text Style | ⌥⌘C / Alt+Ctrl+C [KB] |
| Paste | ⌘V / Ctrl+V [KB] |
| Paste Text Style | ⌥⌘V / Alt+Shift+V [KB] |
| Paste and Match Style | ⌥⇧⌘V / Alt+V [KB] |
| Duplicate | ⌘D / Ctrl+D [KB] |
| Delete | Delete [KB] |
| Select All | ⌘A / Ctrl+A [KB] |
| Deselect | ⇧⌘A / Ctrl+Shift+D [KB] |
| Search | ⌘F / Ctrl+F [KB] |
| Insert Playback Marker data link (Edit menu, stage editor) | — [KB] |
| Spelling and Grammar ▸ Show (⌘:) / Check Document Now (⌘;) | macOS only [KB] |
| Substitutions ▸, Transformations ▸, Speech ▸ | macOS system [INF] |
| Start Dictation | fn fn (macOS) [KB] |
| Emoji & Symbols | ⌃⌘Space (macOS) [KB] |
| Key Mappings… (Windows) | — [KB] |
| Settings… (Windows) | Ctrl+, [KB] |

### 2.4 Presentation

| Item | Shortcut |
|------|----------|
| New Slide | ⇧⌘N / Ctrl+Shift+N [KB] |
| Next Slide | → [KB] |
| Previous Slide | ← [KB] |
| Next Background | ⌘→ / Alt+→ [KB] |
| Previous Background | ⌘← / Alt+← [KB] |
| Clear All | F1 [KB] |
| Clear Slide | F2 [KB] |
| Clear Media | F3 [KB] |
| Clear Props | F4 [KB] |
| Clear Audio | F5 [KB] |
| Clear Messages | F6 [KB] |
| Clear Announcements | F7 (macOS may need fn) [KB] |
| Clear Groups ▸ <each clear group> | — [INF] |
| Configure Clear Groups… | — [KB] |
| Show Triggered Presentation | ⌘L / Ctrl+L [KB] |
| Show Triggered Announcements | ⇧⌘L / Ctrl+Shift+L [KB] |
| Reveal in Library | ⌥⌘L / Ctrl+Alt+L [KB] |
| Show Slide on Stage Screens Only (toggle) | ⌘0 / Ctrl+0 [KB] |
| Arrangement ▸ (list, New Arrangement, Arrangement Manager…) | — [INF] |
| Destination ▸ Presentation / Announcements | — [INF] |
| Timeline ▸ Play/Pause, Record, Go to Beginning | — [INF] |

Note: ⌘0 means Stage-Only in Show mode and "Fit Slide into Edit Window" in Edit mode [KB].

### 2.5 Screens

| Item | Shortcut |
|------|----------|
| Show Audience Screens (toggle) | ⌘1 / Ctrl+1 [KB] |
| Show Stage Screens (toggle) | ⌘2 / Ctrl+2 [KB] |
| Live: <current look> ▸ <look presets> | — [KB] |
| Edit Looks… | ⇧⌘1 / Ctrl+Shift+1 [KB] |
| <Stage screen name> ▸ <stage layouts> (one submenu per stage screen) | — [KB] |
| Edit Layouts… (Stage Editor) | ⌘4 / Ctrl+4 [KB] |
| Configure Screens… | ⌥⌘1 / Ctrl+Alt+1 [KB] |
| Start Capture / Stop Capture | — [KB] |
| Capture Settings… | — [KB] |
| Test Patterns… | — [KB also in View] |

### 2.6 View

| Item | Shortcut (mac / win) |
|------|----------|
| Show (mode) | ⌃S / Ctrl+S [KB] |
| Edit (mode) | ⌃E / Ctrl+E [KB] |
| Reflow (mode) | ⌃R / Ctrl+R [KB] |
| Bible (mode, HoW) | ⌃B / Ctrl+Alt+B [KB] |
| Timers | ⌃C / Ctrl+Shift+C [KB] |
| Messages | ⌃M / Ctrl+M [KB] |
| Props | ⌃P / Ctrl+Shift+P [KB] |
| Stage | ⇧⌘S / Alt+S [KB] |
| Audio Bin | — [INF] |
| Macros | — [INF] |
| Planning Center (PCO Live window, HoW) | ⌃⇧P / Ctrl+Alt+P [KB] |
| ProContent | ⌃⇧R / Ctrl+Shift+R [KB] |
| Media Bin | ⌃V / Ctrl+Shift+V [KB] |
| Calendar | ⌃⌥C / Ctrl+Alt+C [KB] |
| Action Palette | ⌃⇧C / Alt+C [KB] |
| Timecode | — [KB] |
| Test Patterns | — [KB] |
| ProPresenter Control (local web remote) → OpenPresenter "Web Control" | — [KB] |
| Download Manager | n/a / Ctrl+J [KB] |
| Slide View ▸ Grid / Table / Easy, Slides by Group (v21.3) | — [RN] |
| Continuous Playlist (checkable, on by default, key-mappable; §1.5) | — [KB] |

### 2.7 Editor (only in Edit mode / theme / stage / prop / mask editors) [KB]

| Item | Shortcut |
|------|----------|
| Show Fonts | ⌘T / Ctrl+T |
| Bold | ⌘B / Ctrl+B |
| Italic | ⌘I / Ctrl+I |
| Underline | ⌘U / Ctrl+U |
| Bigger | ⌘+ / Ctrl++ |
| Smaller | ⌘− / Ctrl+− |
| Tighten Character Spacing | ⌥⌘[ / Ctrl+Shift+[ |
| Loosen Character Spacing | ⌥⌘] / Ctrl+Shift+] |
| Align Left | ⌘{ |
| Center | ⌘\| |
| Align Right | ⌘} |
| Justify | ⌥⌘\| |
| Bring Forward | ⌥⇧⌘F / Ctrl+Alt+F |
| Bring to Front | ⇧⌘F / Ctrl+Shift+F |
| Send Backward | ⌥⇧⌘B / Ctrl+Alt+B |
| Send to Back | ⇧⌘B / Ctrl+Shift+B |
| Fit Slide into Edit Window | ⌘0 / Ctrl+0 |
| Insert ▸ Text, Shape ▸, Media…, Video Input ▸, Web, Ticker, Linked-text objects | — [INF] |
| Align ▸ (left/centre/right/top/middle/bottom, distribute) | — [INF] |
| Lock / Unlock, Hide / Show object | — [INF] |

### 2.8 Calendar (contextual — only while the Calendar window is frontmost) [KB]

| Item | Shortcut |
|------|----------|
| Enable Calendar (toggle) | has a shortcut [KB, key unspecified] → OpenPresenter ⌘⇧E [EST] |
| New Event | has a shortcut [KB] → OpenPresenter ⌘⇧N in calendar context [EST] |

### 2.9 Window

| Item | Shortcut |
|------|----------|
| Minimize | ⌘M / n/a [KB] |
| Zoom | — |
| Find My Mouse | ⌥M / Alt+M [KB] (draws a pulse around the cursor on all screens) |
| New Windowed Output ▸ <screen> | — [KB] |
| Bring All to Front | — |

### 2.10 Help

ProPresenter Help (→ OpenPresenter docs), Keyboard Shortcuts, Release Notes, Report an Issue… [KB "Help ▸
Report an Issue"], Send Logs, API Documentation (also button in Network settings) [KB].

---

## 3. Modes, panels and inspectors

### 3.1 Show mode

Default mode. Layout = §1. Purpose: operate live. Behaviour rules:

1. Clicking a slide triggers it immediately (no preview/program step; there is no "cue then take").
   Triggering a slide fires all its enabled actions in list order, each after its own delay [PROTO
   `Action.delay_time`].
2. The selected presentation is not live until a slide is clicked. "Show Triggered Presentation"
   (⌘L) re-selects whatever is live [KB].
3. Presentations targeting **Announcements** play on the Announcements layer, independent of the
   normal Presentation layer; their live slide is marked green [KB].
4. Go To Next timers (per slide) auto-advance; last slide may "Loop to Beginning" [KB]. Disabled
   slides are skipped during auto-advance [KB].
5. Arrows/space move the live cursor through the active arrangement order (not raw slide order).
6. End of presentation → Next Slide continues into the next playlist item when the presentation was
   opened from a playlist [INF]; from a library it stops on the last slide.
7. Media cues inside presentations follow their layer type (Background = Media layer; Foreground =
   Media layer above background with its own end behaviour [PROTO LayerType]). A Background stays when the
   slide changes. A Foreground leaves with the next slide, and one that is triggered by itself clears the
   Slide layer [KB "Backgrounds and Foregrounds", known from search results only]. One that comes with a
   slide, by its actions or a macro of them, stays under the words of that slide [INF].
8. Re-triggering the live slide re-fires its actions; media re-trigger follows the Re-Trigger
   setting (Automatic/Always/Never) [KB].

#### 3.1.1 Groups, labels, arrangements [KB/PROTO]

- Group a slide: right-click ▸ Group ▸ <name> or Other… (new) [KB]. A group spans consecutive
  slides; changing the group of the first slide of a run regroups subsequent untagged slides [INF].
- Group colour/hot key come from the global Groups list (Settings ▸ Groups) or a local override
  [PROTO `Presentation.CueGroupPlacementNode.GroupNode` has name, color, hot_key,
  application_group_identifier].
- Labels: per-slide text+colour tag [PROTO `Action.Label`]; global list in Settings ▸ Groups (Labels).
- Arrangements: header button opens a strip with "Master ▾" dropdown → New Arrangement,
  Arrangement Manager (create, remove, rename, duplicate) [KB]. Group tokens (coloured pills) are
  dragged from the Groups palette into the arrangement row; repeats allowed; drag out to remove.
  The arrangement selected in a playlist item is stored per playlist item [PROTO
  `PlaylistItem.Presentation.arrangement`].
- Planning Center sequences can generate arrangements (setting) [KB]; v21.4 applies custom
  sequences on import [RN].

#### 3.1.2 Slide notes [KB/PROTO]

Each slide has operator notes (RTF) [PROTO `PresentationSlide.Notes.rtf_data`]. Shown in Table
view and on stage layouts via "Slide Notes" linked text (current/next) [KB]. Edited in the editor
notes pane or in Table view inline [INF]. Presentation-level notes [PROTO `Presentation.notes`]
("Operator Notes" linked text) [KB].

#### 3.1.3 Hot keys [PROTO/INF]

Groups, slides (cues), playlists, macros, props, timers and clear groups may each have a hot key
[PROTO `HotKey` on Group, Cue, Playlist, Layer; `KeyMapping` targets clear_group, cue, group, macro,
prop, timer]. Single key (A–Z, 0–9, F-keys, keypad). Pressing a group hot key in Show mode jumps to
the first slide of that group in the current presentation. Hot key letter is drawn as a badge on
the thumbnail [INF].

#### 3.1.4 Go To Next timer [KB/PROTO]

Per slide: "Go to Next Timer…" dialog: time (seconds, decimals), Loop to Beginning (last slide)
[KB]. Stored as `Cue.completion_target_type` (None/Next/Random/Cue/First), `completion_action_type`
(First/Last/After Action/After Time), `completion_time` [PROTO]. Presentation-wide "slide show
duration" applies to all slides [PROTO `slide_show_duration`]. Linked text "Auto Advance Time
Remaining" (Presentation or Announcement source) [KB/PROTO].

#### 3.1.5 Timeline [KB]

- Opened by the Timeline button in the presentation header; panel slides up below the slide view.
- Tracks (top→bottom): Slides, Media, Audio, Actions [KB].
- Controls: Record (red circle), Play/Stop, playhead, duration field (drag end or type), Loop,
  **Timecode** checkbox with start offset HH:MM:SS:FF [KB/PROTO `Timeline.timecode_enable`,
  `timecode_offset`, `loop`, `duration`, `audio_action`].
- Record mode: anything triggered while playing is placed at the playhead [KB]; turn Record off
  afterwards.
- Edit: drag cues to retime, delete cues, right-click to insert, drag media/actions in [KB].
- Remote control via API/Remote/Stream Deck; triggerable by timecode (§4.20) [KB].
- Clear groups may optionally stop timelines (gear next to Presentation/Announcements) [KB].

### 3.2 Edit mode (Presentation Editor)

#### 3.2.1 Layout [KB/INF]

```
+-------------------+-----------------------------------------------+------------------+
| SLIDE NAVIGATOR   | EDITOR TOOLBAR: [T Text] [Shape▾] [Media]     | INSPECTOR        |
| (thumbnails, by   | [Video Input▾] [Web] [Linked▾] ... [Stickers] | tabs depend on   |
|  group, + button) +-----------------------------------------------+ selection:       |
|                   |                                               |  object: Text /  |
|                   |          CANVAS (slide at zoom, rulers        |  Shape / Build   |
+-------------------+          optional, guides, handles)           |  none: Slide /   |
| OBJECT LIST       |                                               |  Build /         |
| (z-order, drag;   |                                               |  Presentation    |
|  eye, lock, name) +-----------------------------------------------+                  |
|                   | NOTES (slide notes, collapsible) | zoom ─o─ Fit|                  |
+-------------------+-----------------------------------------------+------------------+
```
- Slide Navigator lists the presentation's slides (grouped), "+" adds slide; right-click: rename
  group, duplicate, delete, copy/paste [KB for theme editor; INF here].
- Object List: "Z-order" draggable list; right-click → rename, hide, lock, delete [KB].
- Canvas: content outside the slide bounds is kept but not output [KB]. Text box overflow shows a
  "+" handle at the bottom of the box (warning) — click to grow [KB]. Double-click text to edit;
  overlay edit mode for single-line transformed text [KB].
- Toolbar: Text, Shape (Rectangle, Rounded Rectangle, Ellipse, Isosceles Triangle, Right Triangle,
  Rhombus, Star, Polygon, Right Arrow, Double Arrow, Custom path) [PROTO Shape.Type], Media
  (image/video as slide object), Video Input, Web content [PROTO WebContentTypeProperties], Ticker
  (scrolling text) [PROTO], **Stickers** (last icon on the right; v22) [KB], alignment and
  arrange buttons [INF].
- Fit Slide into Edit Window ⌘0 [KB]. Zoom slider bottom right [INF].
- Edits auto-save; there is no Save command [KB "automatically saves"].

#### 3.2.2 Inspector — Text tab [KB/PROTO]

Sections in order (each collapsible):

1. **Font**: family, typeface (style), size, Bold/Italic/Underline buttons; Capitalization
   (None, All Caps, Small Caps, Title Case, Start Case) [PROTO]; Character spacing (kerning) [PROTO];
   Baseline / superscript [PROTO `superscript`]; Ligatures default/none [PROTO]; Character size mode
   (Normal, Scaled by document height/width) [PROTO].
2. **Text Color** (click opens fill menu) [KB]: Color · Gradient (two+ stops, "stretch to document
   bounds") · Text Cut Out · Media Fill (opens Media Inspector for filters/effects/invert/blur) ·
   Background Blur (Saturation, Blur Amount) · Color Invert [KB/PROTO]. Also "Remove Line Returns"
   control lives under this section [KB].
3. **Highlight** (text background colour) [PROTO `background_color`].
4. **Underline / Strikethrough**: style None/Single/Thick/Double; pattern Solid/Dot/Dash/Dash-Dot/
   Dash-Dot-Dot; by word; colour [PROTO].
5. **Alignment**: horizontal Left/Center/Right/Justified/Natural [PROTO]; vertical Top/Middle/Bottom
   [PROTO].
6. **Scaling** ("Text Scaling"): None · Adjust Container Height · Scale Text Down · Scale Text Up ·
   Scale Text Up/Down [PROTO ScaleBehavior].
7. **Margins**: left/right/top/bottom [PROTO EdgeInsets].
8. **Line / Paragraph**: line spacing, line height multiple, min/max line height, paragraph spacing
   before/after, first-line indent, head/tail indent, tab stops, default tab interval [PROTO
   Paragraph].
9. **List**: enable; type Box, Check, Circle, Diamond, Disc, Hyphen, Square, Decimal, lower alpha,
   upper alpha, lower roman, upper roman; prefix; suffix; starting number [PROTO TextList].
10. **Stroke**: enable, width, colour (text outline) [PROTO stroke_width/stroke_color].
11. **Shadow**: enable, colour, opacity, angle, offset, blur radius [PROTO Graphics.Shadow].
12. **Line Transform**: None · Single Line · One Word Per Line · One Character Per Line · Replace Line
    Returns (with delimiter field) [PROTO Text.Transform + transformDelimiter].
13. **Line Background** (line fill mask): enable; Full Width / Line Width / Max Line Width; height,
    vertical, width, horizontal offsets [PROTO LineFillMask]. Used for lower-third "box behind each
    line" looks.
14. **Scrolling**: checkbox; Direction (arrow buttons L/R/U/D); Start Position (Automatic /
    Off-Screen); Speed slider; Feathering left/right with lock; Repeat; Distance (px gap) [KB/PROTO
    TextScroller].
15. **Linked Text**: checkbox + source menu (full list §4.12) + per-source format options [KB].
16. **Chords**: show chords, notation Chords / Numbers / Numerals / Do-Re-Mi, chord colour [PROTO
    ChordPro]. Chord-per-character custom attributes [PROTO CustomAttribute.chord].

Theme editor's Text tab additionally: "All Caps" default, auto text scaling default [KB].
Formatting preservation rule through alternate themes: only "special" runs (bold, italic, underline,
colour differing from the rest of the box) survive; position/size always come from the theme [KB].

#### 3.2.3 Inspector — Shape tab [KB/PROTO]

1. **Name** (object name — critical for theme mapping and Bible verse/reference boxes) [KB].
2. **Geometry**: X, Y, W, H (px in slide space), aspect-ratio lock, Rotation (°), Flip (None/
   Vertical/Horizontal/Both), Opacity [PROTO Element]. Shape-specific: roundness (rounded rect),
   number of sides (polygon), points + inner radius (star), arrow corner point (arrows) [PROTO].
3. **Fill** (checkbox + type): Color · Gradient (Linear / Radial / Angle, angle, length, stops with
   position & blend point) · Media (file + Inspector button + Scaling Fit/Fill/Stretch/Custom/
   Scale+Blur; scaling is within object bounds) · Background Blur (saturation, blur) · Color Invert
   · Video Input · Web page · and in stage layouts: slide object, current/next slide image, screen
   preview, chord chart, Planning Center Live, group colour, capture status colour [KB/PROTO].
   Background effects stack (blur + invert) [KB].
4. **Stroke**: enable, style Solid / Square Dash / Short Dash / Long Dash, width, colour, custom
   dash pattern [PROTO].
5. **Shadow**: enable, colour, opacity, angle, offset, radius [PROTO].
6. **Feather**: enable, style Inside / Center / Outside, radius [PROTO].
7. **Visibility**: checkbox; show/hide when conditions match: All / Any / None; conditions:
   Element (other object) has text / has no text · Timer has time remaining / has expired / is
   running / not running · Video Countdown has time remaining / expired / running / not running /
   looping / not looping · Audio Countdown (same six) · Capture active / inactive · Video Input N
   active / inactive [KB/PROTO VisibilityLink].
8. **Lock** / **Hidden** toggles [PROTO locked, hidden].

#### 3.2.4 Inspector — Build tab [KB/PROTO]

- With an object selected: **Build In** "Add Build…" → transition picker (same list as Advanced
  Transitions, category menu at top-left defaults to All; v22 category **Text Animations**) [KB].
  **Build Out** "Add Build…" (removed when a text animation is used — it handles both) [KB].
  "Change" swaps the effect; per-effect parameters below the preview.
- Text animation parameters (v22): Grouping (By Character / By Word / By Line / All at Once),
  Direction (From Left / Center / From Right — some only), Motion (None / Grow / Shrink / Up / Down),
  Style (Subtle / Standard / Dramatic; only when Motion ≠ None), Duration slider, "Reset to Default
  Parameters" [KB/PROTO EffectVariable types].
- **Delivery**: All At Once / By Bullet / Underline (fill-in-the-blank reveal) [KB/PROTO
  TextRevealType], "reveal from index" [PROTO].
- **Start**: On Click / With Previous / After Previous / With Slide (UI: "After Transition") [KB/PROTO
  Build.Start]; **Delay** seconds [PROTO].
- **Build Order** list at the bottom: drag to reorder builds [KB/PROTO element_build_order].
- With nothing selected: Build tab offers the **slide transition** ("Add Build…" sets a per-slide
  transition) [KB].
- In Show mode, a slide with On Click builds advances builds first, then the next slide [KB stickers].

#### 3.2.5 Inspector — Slide tab (nothing selected) [KB/PROTO]

- **Background**: checkbox + colour (slide background colour; sits ABOVE the media layer since 7.11)
  [KB]. Settings ▸ Screens "Ignore Background Colors" suppresses it on output [KB].
- **Size** (inherits presentation; per-slide override) [PROTO Slide.size; INF].
- **Label**, **Group** shortcuts [INF].
- **Notes** shortcut to notes pane [INF].
- **Alignment guides** (user guides list) [PROTO guidelines].

#### 3.2.6 Inspector — Presentation tab (nothing selected) [KB/PROTO]

- **Size**: drop-down of configured screen sizes + presets (1920×1080, 1280×720, 3840×2160, 1024×768,
  custom W×H); yellow warning when it matches no screen [KB].
- **Background**: checkbox + Color / Gradient (presentation background colour) [KB/PROTO Background].
- **Transition**: checkbox → Advanced Transitions window; "Default" reverts to global [KB].
- **Category**, **Notes** (operator notes), **Music Key** original/user key + scale [PROTO Music],
  **Chord Chart** file link [PROTO], **CCLI…** (opens CCLI editor), **Destination**
  (Presentation/Announcements) [PROTO content_destination], **Slide Show Duration** [PROTO].

#### 3.2.7 CCLI Editor (More ▾) [KB/PROTO]

Per presentation: Song Title, Author, Artist Credits, Publisher, Copyright Year, CCLI Song Number,
Album, Artwork (image), Display copyright (checkbox) [PROTO Presentation.CCLI]. Batch list of
presentations on the left [INF]. Global display settings in Settings ▸ General (§4.21).

#### 3.2.8 Stickers (v22) [KB]

Editor toolbar → Stickers window: categories Featured, Icons, Shapes, Characters, Crosses, Effects,
Elements; "See all"; Filter field; hover previews animation; drag or double-click to add; becomes a
looping media object (Shape ▸ Fill ▸ Inspector for effects/colour). OpenPresenter: P2, generic animated
sticker pack format (our own assets).

### 3.3 Reflow mode [KB]

- All slide text of the presentation in one scrolling editor; each slide is a block with a
  thumbnail preview column on the right (size slider bottom-right) [KB].
- Insert Slide Break: toolbar button or **⌥Return** (Alt+Enter on Windows [INF]) splits at cursor.
- Delete at start of a slide block merges it with the previous slide.
- Return inserts a line break inside a slide.
- Each slide block has a disclosure arrow → group, transition, theme options [KB].
- New slides inherit the formatting/theme slide of the slide they were split from [INF].
- Only edits the first (or name-matched) text element of each slide [INF].

### 3.4 Bible mode [KB]

Layout: translations list (left, installed translations); top bar: **Book ▾** menu (book → chapter),
passage field (accepts abbreviations: "Matt 1 2 3" = Matthew 1:2-3; Enter to search), keyword
search field (right); "+" next to the main translation adds secondary translations (multi-version
slides) [KB]. Centre: generated slides (triggerable live like a presentation). Transitions button
(Bible-specific transition, does not follow global) [KB]. OpenPresenter: next to the gear under the translations;
kept in the app settings (it starts as the global slide transition) and written into the generated presentation, so
passages saved to a library keep it.

**Options ▸ Slide Options** [KB]:
- Template (theme) picker / New Theme.
- Per translation: Verse → text box (by object name) and Reference → text box | "With Verse" |
  "None" (None for both = no slides).
- Show Verse Numbers; Break on New Verse (forced on with multiple translations); Display Translation;
  Preserve Font Color (red letters).
- References: Verse References (only with Break on New Verse) / Passage Each / Passage Last / No
  Reference.
- Import Library (destination library for saved scripture).

**Cog menu (lower-left)**: Save as Presentation · Copy to Current Presentation (after the selected
slide, else at end) · Save to Selected Playlist (after the selected item, else at end) [KB].
**Previous Verse / Next Verse** buttons, also on saved Bible presentations; cross chapter
boundaries [KB]. Bible slides are generated at the first audience screen's resolution [KB].
Bible reference metadata saved in the presentation [PROTO BibleReference].
Bibles are licensed downloads (account) [KB]; OpenPresenter: import open formats (OSIS, Zefania XML,
USFM, SWORD modules) — P1.

### 3.5 More ▾ editors

All share the editor shell of §3.2 (navigator + object list + canvas + inspector):

| Editor | Navigator content | Extra inspector items |
|--------|-------------------|----------------------|
| Theme Editor | Theme selector + theme slides ("+" adds theme slide; rename/duplicate/delete) [KB] | **Theme** tab: theme size, background colour, media actions (applied to Media layer) [KB]; media button adds media to the slide layer [KB] |
| Stage Editor | Stage layouts ("+" → preset layouts or Blank; copy/paste/duplicate/delete/rename) [KB] | Layout properties; **Show ▸ <stage screen>** button bottom-right [KB]; toolbar of stage objects (§4.10) |
| Props Editor | Props (by collection) | Prop: transition, Auto Clear (enable, duration / follows prop duration) [PROTO PropSlide, PropTrigger] |
| Masks Editor | Masks | Mask shapes; fill semantics (§4.5) |
| CCLI Editor | Presentations | CCLI fields (§3.2.7) |

### 3.6 Media Inspector [KB/PROTO]

Opened by right-click ▸ Inspector on a media cue (Media Bin, Audio Bin, slide action, Shape ▸ Fill).
For audio only Information, Properties (Type, Playback Behavior, In/Out, Fades, Play Rate, Duration, Delay) and
Audio apply, with a waveform to scrub [KB].
Left: preview with elapsed/remaining, playback markers on the scrubber, transport. Multi-select →
drop-down at top-left to choose the item. Tabs (icon tabs, top-right; only relevant ones shown):

1. **Information**: Name, Thumbnail (+ set custom thumbnail / use current frame), Details (codec,
   resolution, frame rate, duration, file path, size, colour format SDR/HDR) [KB/PROTO Metadata].
2. **Properties**: Alignment (9-point: TL, TC, TR, ML, MC, MR, BL, BC, BR) · Scaling (Fit, Fill,
   Stretch, Custom (+ custom bounds/rotation/aspect lock)) · Blur background ("Scale + Blur") ·
   Cropping (enable + L/R/T/B insets) · Rotation (0/90/180/270 native) + flip H/V · Layer
   (Foreground / Background) · Playback Behavior (Stop / Loop / Loop for Count (times) / Loop for
   Time (seconds)) · Soft loop + duration · Re-Trigger (Automatic / Always / Never; Automatic =
   background+Stop re-triggers, background+Loop doesn't, foreground always) · End Behavior (Stop,
   Stop on Black, Stop on Clear, Fade to Black, Fade to Clear) · In point / Out point / End point ·
   Fade in / Fade out (+ durations) · Delay · Play Rate · Duration (computed) · Hardware decoding
   (Automatic/Disabled) · Alpha type (straight/premultiplied) · Thumbnail position [KB/PROTO].
3. **Transition**: per-cue transition (else global media transition) [KB].
4. **Effects**: effect stack + effect presets (§4.18) [KB].
5. **Audio**: master volume, per-channel volume/mute, routing matrix (media channels × OpenPresenter
   channels) with Mapping ▸ Auto / Clear [KB/PROTO AudioProperties].
6. **Playback Markers**: list (colour, timecode, name, actions); Add Marker at playhead; right-click
   timeline to add; context menu: Rename, Color, Add/Edit/Remove Action, Cut/Copy/Paste/Duplicate,
   Delete, Move to Playhead; drag actions/show controls/media onto a marker; drop an action in empty
   space to create a marker+action [KB/PROTO PlaybackMarker].

Images show only Information, Properties, Transition, Effects [KB].

### 3.7 Advanced Transitions window [KB]

- Left: transition list with category filter drop-down (All, Recent, Favorites, then type categories;
  v22 adds Text Animations for builds) [KB].
- Right: selected transition's parameters (always Duration; plus direction, colour, easing, etc.).
- Preview box above the name: drag from left edge to right to scrub the transition [KB].
- Star icon saves the configured transition as a named Favorite (multiple per type) [KB].
- "Default" (top-left) reverts the context to the global transition [KB]; for Props, Messages and Bibles, which do
  not follow it, to Dissolve 0.5 s.
- Global slide transition and global media transition buttons offer Cut, Dissolve (0.1–5.0 s), and
  "Advanced…" [KB].
- OpenPresenter transition set (P1 minimum): Cut, Dissolve, Fade Through Color, Push (4 dir), Wipe (8 dir),
  Slide/Move In (4), Reveal (4), Zoom In/Out, Iris/Circle, Blur Dissolve, Flip (3D), Cube (3D),
  Page Curl, Swap, Doorway, Ripple, Mosaic, Light Leak [INF — exact PP list unpublished].
- Hierarchy (most specific wins): object build > slide transition > presentation transition >
  global slide transition. Media: cue transition > global media transition. Props, Bibles and
  Messages have their own transition buttons and do NOT follow global [KB].
- Looks have their own cross-dissolve duration (§4.3) [KB].
- With Cut slide transition, text animations of outgoing and incoming slides overlap; with Dissolve
  the outgoing slide dissolves quickly while the incoming animates [KB].

---

## 4. Output system and modules

### 4.1 Screens configuration (Screens ▸ Configure Screens…, ⌥⌘1) [KB/PROTO]

Window layout [KB/INF]:
- Left list with two sections, **Audience** and **Stage**, each with a "+" button. Right-click a screen:
  Rename, Delete, **Disable/Enable** (v22; disabled = greyed, not rendered, not in Preview drop-down or
  Windowed Output list, Screen Preview links show nothing; local-only setting) [KB]. Swipe-left delete
  on trackpads (macOS).
- "+" menu: every detected output — system displays, NDI (virtual), SDI/DeckLink/AJA/Bluefish (if
  hardware), Syphon (macOS), **New Placeholder** (offline design: name + resolution), plus **Mirrored…**,
  **Grouped…**, **Edge Blend…** [KB].
- Centre: visual of the screen arrangement (boxes per output; click to select an output; for mirrored,
  the left-most is primary; count selector top-right) [KB].
- Right: tabs for the selected screen/output:
  - **Hardware**: Output device drop-down (device + mode/resolution/refresh), info (name, size,
    vendor, serial), Format **SDR / HDR Rec.2100 HLG / HDR Rec.2100 PQ** (Windows displays: SDR & PQ
    only; SDI all three) [KB/PROTO RenderFormat], HDR max-nits offset [PROTO], video delay (frames)
    [PROTO], Blackmagic key mode Internal/External + blend [PROTO].
  - **Screen**: name, colour (background "Screen Color" = bottom layer) + enable [PROTO
    background_color(_enabled)], bounds / sub-screen rect, aspect lock, rotation, corner pinning
    (TL/TR/BL/BR points) [PROTO CornerValues].
  - **Color Adjustment**: gamma, black level, red/green/blue level, brightness, contrast [PROTO].
  - **Alpha Key** (SDI/NDI/displays): None / Straight / Premultiplied; key output destination
    (another display or the device's second connector); Internal vs External key [KB/PROTO
    AlphaSettings].
  - **Edge Blend** (click blend region): Width, Mode Linear/Cubic/Quadratic, Radius, Intensity;
    Color Adjustment tab: black level per side [KB/PROTO EdgeBlend].
- Bottom: **Test Patterns** button [KB]; "Bit Depth/HDR" section → Settings ▸ Screens [KB].
- Screen arrangement types [KB/PROTO]: **Single** (one screen → one output), **Mirror** (one screen →
  N outputs), **Grouped** (rows × columns video wall), **Edge Blend** (2–3+ projectors, overlaps).
- Limits: v18.2 raised the cap to 16 screens [RN]; OpenPresenter: no hard cap, warn above 16.
- Output types [PROTO OutputDisplay.Type]: Screen (system display, fullscreen borderless window on
  that display), Card (SDI), NDI, Syphon, Custom. OpenPresenter on Linux: system displays (Wayland/X11
  fullscreen), NDI (SDK, P1), DeckLink (P2), Spout/Syphon equivalents (P2; on Linux use PipeWire
  video stream as a "virtual output").
- **Windowed Output** (v18): any screen in a movable/resizable window, multiple allowed, opened from
  Window menu or Preview drop-down [KB].
- **Show Performance Statistics On Screen** (Settings ▸ Screens) overlays internal vs output fps [KB].
- Audience/Stage toolbar toggles only affect system displays; SDI/NDI/Syphon always render [KB].

### 4.2 Output layers [KB]

Fixed layer stack, bottom → top (composited per audience screen, filtered by the active Look):

| # | Layer | Content | Clear key |
|---|-------|---------|-----------|
| 0 | Screen Color | Per-screen colour from Configure Screens | — |
| 1 | Video Input | Live inputs (cameras, NDI, AirCast) | Clear Live Video (button) |
| 2 | Media | Background & foreground media cues, media actions, video/audio streams (video) | F3 |
| 3 | Presentation Background Color | Presentation-level background colour | (with slide) |
| 4 | Slide Background Color | Slide background colour (above Media since 7.11) | (with slide) |
| 5 | Slide | Slide elements (text, shapes, slide-object media) | F2 |
| 6 | Announcements | Second presentation running independently | F7 |
| 7 | Props | Prop overlays (bugs, lower-thirds) | F4 |
| 8 | Messages | Message overlays | F6 |
| 9 | Mask | Look's mask | — (Look) |
| — | Audio | Audio bin tracks, audio actions, audio streams (non-visual; Tune vs Sound Effect sub-layers) | F5 |

Rules [KB]:
- Background colours enabled on a slide hide BACKGROUND media below them; FOREGROUND media still
  shows (foreground media renders above the background colours). Ignore Background Colors (Settings ▸
  Screens) disables them globally.
- API layer names [PROTO API_v1_LayerType]: audio, props, messages, announcements, slide, media,
  video_input.
- Clear action targets [PROTO Action.ClearType]: All, Audio, Background (media), Live Video, Prop,
  Slide, Logo (legacy), Messages, Audio Effects.

### 4.3 Looks (Screens ▸ Edit Looks…, ⇧⌘1) [KB/PROTO]

- Window: Look presets list (left; right-click Delete; rename by clicking the name in the header);
  grid with one **column per audience screen** and **rows per layer**: Mask (drop-down), Messages,
  Props, Announcements, Presentation (checkbox + **Theme** drop-down = alternate theme; "Remove
  Alternate Theme"), Media (presentation background), Video Input [KB/PROTO ProScreenLook:
  messages_layer_enabled, props_layer_enabled, announcements_enabled, presentation_foreground_enabled,
  template_document_file_path + template_slide_uuid, presentation_background_enabled,
  live_video_enabled, mask_uuid].
- **Enable Identify**: overlays labels on outputs to identify layers/screens [KB].
- **Look Transition Duration** slider bottom-left (per look; cross-dissolve only; 0 = cut) [KB].
- **Make Live** button [KB]. Live look also selectable from: toolbar Looks popover, Screens ▸ Live:
  <look> ▸, slide action "Audience Look", macro action, API, Network Link [KB].
- Stage screens are not in Looks; they use stage layouts [KB].
- Timing: Look-only trigger uses look duration; slide+look simultaneous → slide uses slide
  transition, look change uses look duration; media + look → media keeps its own transition [KB].
- Storage: `ProAudienceLook` (uuid, name, screen_looks[], original_look_uuid, transition_duration);
  workspace holds `audience_looks` and `live_audience_look` [PROTO].

### 4.4 Clear groups (right-click clear button ▸ Configure Clear Groups…) [KB/PROTO]

- List on the left ("+" top-left adds; right-click ▸ Delete). Default single group **Clear All**
  (editable; if edited there is no true clear-all unless recreated).
- Attributes: **Name**, **Icon** (built-in set or custom image), **Tint** checkbox + colour [KB].
  Built-in icon enum [PROTO]: Custom, digits 0–9, All, Megahorn, Play, Bulb, Sunglasses, Arrow,
  Target, Star, Sun, Bell, Paperclip, Flask, Eyeglasses, Cupcake, Slide, Hat, Flower, Heart, Message,
  Audio, Cloud, Exclamation.
- Elements (checkboxes): **Music** (Tune-type audio), **Audio Effects** (Sound-Effect-type audio),
  **Messages**, **Props**, **Announcements** (gear: also stop announcement timeline), **Presentation**
  (all slide elements incl. slide-object media; gear: stop presentation timeline), **Presentation
  Media** (media actions, not slide-object media), **Video Input** [KB/PROTO layer_targets,
  timeline_targets].
- Extra flags [PROTO]: `is_hidden_in_preview` (don't show button under preview),
  `clear_presentation_next_slide` (OpenPresenter UI: "Next slide click re-shows presentation from start"
  — [INF] semantics, verify).
- Each clear group becomes a button in the clear row, an action (Clear ▸ Clear Group ▸ <name>), a
  key-mappable command and an API target [KB/PROTO].

### 4.5 Masks [KB/PROTO]

- Created in More ▾ Masks Editor; a mask is a slide (`ProMask.base_slide`, name) [PROTO].
- Semantics [INF]: shapes in the mask define what is hidden; area outside the mask's filled shapes
  shows content (or inverse via fill: black = blocked, transparent = visible). Used for "projection
  mapping"-style cut-outs and custom output shapes.
- Assigned per screen in a Look (Mask row drop-down), or via Mask action [KB/PROTO ACTION_TYPE_MASK].
- Topmost layer.

### 4.6 Announcements layer [KB]

- Presentation header Destination ▸ Announcements turns the target icon green; library/playlist row
  shows the green badge.
- Enable Announcements on the intended screens in Looks and disable layers beneath it if the screen
  should show only announcements [KB].
- Typical loop: Go To Next timers on all slides + Loop to Beginning on the last [KB].
- Independent transport (Announcements in transport selector); clear with the megaphone (F7).
- ⇧⌘L Show Triggered Announcements.

### 4.7 Props [KB/PROTO]

- Show Controls ▸ Props: grid of prop thumbnails; click toggles show/hide (multiple props may be up
  simultaneously unless "single prop" collection mode) [PROTO single_prop_enabled]; "+" creates prop
  in Props Editor; right-click ▸ Edit… (Props Editor), Rename, Delete, Move To/Add To collection.
- Collections drop-down (like macros) [PROTO PropCollection].
- Props panel has its own transition button [KB]: opens the Advanced Transitions window (§3.7); stored as
  `PropDocument.transition`. Files with only a duration there are a Dissolve of that length. The number beside the
  button changes the duration and keeps the effect. Props play it when they come and when they go.
- Prop options: Auto Clear enable, duration, "follows prop duration" (video length) [PROTO].
- Prop action: Trigger (with auto-clear override) or Clear [PROTO PropType].

### 4.8 Messages [KB/PROTO]

Show Controls ▸ Messages:
- Left list of messages (active ones marked; click to clear active from list) [KB]; "+" new; Delete key
  deletes.
- **Edit** button (top-right) expands the editor:
  - Message text field (free text + tokens inline).
  - **Add a Token ▾**: Text token (named field → becomes an input box) · Timer tokens (each timer;
    hover → choose) · Clock token [KB/PROTO Message.Token text/timer/clock].
  - Per-token value fields; timer token overrides (type, duration, format, overrun) [KB/PROTO
    TokenValueTimer].
  - **Theme** (theme slide used for layout; text box receives the message) [KB].
  - **Dismiss / Clear behaviour**: Manually · After Timers Expire · After Time (seconds) [KB/PROTO
    ClearType].
  - **Transition** button (messages-specific, for all messages) [KB]: as for props (§4.7), but `MessageDocument` has no
    field for it, so it is kept in the app settings.
  - "Visible on network" (show in remotes) [PROTO visible_on_network].
  - **Show** / **Hide** buttons.
- Messages layer sits above props. Messages can be configured/triggered remotely and over Network
  Link (index-based) [KB].
- Linked text "Message" data link shows a message's text in a theme/stage object [PROTO message_text].

### 4.9 Timers & clocks [KB/PROTO]

Show Controls ▸ Timers (⌃C):
- "+" adds a timer (default Countdown, name "Timer"). Row: collapse arrow, type button (clock icon
  menu), name field, configuration, **Overrun** checkbox, reset (circular arrow), live time readout,
  **Start/Stop** toggle [KB]. Collapsed row: name, reset, time, Start/Stop [KB].
- Types [KB/PROTO]:
  - **Countdown**: duration HH:MM:SS; input auto-normalises ("5:00" → 00:05:00) [KB].
  - **Countdown to Time**: time of day + AM / PM / 24h (input assumes hours first) [KB].
  - **Elapsed Time**: start time, optional end time (stops there unless overrun) [KB].
- Overrun: countdowns continue negative; elapsed continues past end [KB].
- Timer actions [PROTO]: Start, Stop, Reset, Reset and Start, Stop and Reset, Increment (by amount);
  "Set Configuration" option replaces type/duration when triggered [KB].
- Triggers: Timers panel, Messages panel, playlist **Header** (header settings: timer, action,
  Set Configuration, Trigger button) [KB], slide action, macro, playback marker, API, Network Link,
  MIDI/DMX [KB].
- System clock: global `Clock` format (date style None/Short/Medium/Long/Full, time style, 24 h)
  [PROTO]; clock source setting [PROTO Preferences.Screens.clock_source].
- Timer display format (linked text / tokens) [KB/PROTO Timer.Format]: per unit (hours, minutes,
  seconds, milliseconds) styles: Short "m" (no leading zero), Long "mm" (leading zero), Remove-if-zero
  short, Remove-if-zero long, Hidden "--" (folds into the next unit, e.g. 75:00 or 4500); flags:
  wall-clock time, 24-hour, show milliseconds only under one minute [KB/PROTO].
- **Color Triggers** on timer text: list of (time, colour) — colour changes as time passes the
  trigger; with overrun the last colour persists [KB/PROTO ColorTrigger].
- Video Countdown (time remaining in the playing video; source Presentation or Announcement; ignore
  looping videos), Audio Countdown (ignore looping audio) [KB/PROTO].
- Storage: `TimersDocument` (clock + timers) [PROTO].

### 4.10 Stage screens, layouts and objects [KB/PROTO]

- Stage Editor: More ▾ ▸ Stage Editor or Screens ▸ Edit Layouts (⌘4) [KB].
- Layout list (left): "+" → choose preset layout or Blank [KB]; right-click copy/paste/duplicate/
  delete/rename [KB]. Presets to ship (our own designs) [INF]: Current/Next, Current/Next + Clock,
  Current Slide + Notes, Lyrics Only (large), Countdown + Message, Multiview 2×2.
- **Assign**: "Show" button bottom-right of the editor → pick stage screen [KB]; Show Controls ▸
  Stage tab; Screens ▸ <stage screen> ▸ <layout> [KB]; Stage Layout action (per stage screen layout
  map + Slide target No Change / Stage Only / Stage + Audience) [KB/PROTO StageLayoutType]; macros,
  playback markers, API, Network Link.
- Stage layout action persists until changed manually or by another action [KB].
- **Stage objects** (big "+" / toolbar in Stage Editor) [KB]:
  - Current Slide / Next Slide — text only, image, or notes.
  - Screen Preview (any audience or stage screen; used for multiviewers) [KB].
  - Chord Chart (from editor chord charts / ChordPro) [KB/PROTO ChordChart, ChordProChart].
  - Stage Message (with flash + flash colour) [KB/PROTO StageMessage].
  - Planning Center Live timer (Dark/Light theme; Full Item Length / End Item On Time / End Service
    On Time) [KB/PROTO PCOLive].
  - Timers (each timer), System Clock, Video Countdown, Audio Countdown [KB].
  - Group Name / Group Color (current slide, next slide, next group) [KB/PROTO].
  - Slide Label text/colour (current/next) [PROTO].
  - Capture status text / elapsed / status colour [KB/PROTO].
  - Playback Marker data link (time to marker / marker name / marker colour; marker: first, previous,
    next, last, by name; destination presentation/announcement/audio) [KB/PROTO].
  - Timecode text / Timecode status [PROTO].
  - Shapes and text boxes [KB].
- Stage objects are ordinary text/shape elements with data links; full Text/Shape inspectors apply
  [KB]. Visibility conditions (e.g. show Video Countdown only while a video plays) [KB].
  OpenPresenter: the Text and Shape tabs of the Edit inspector, without Scrolling, Ticker, Linked Text and Chords (the
  object keeps the link it was added with); an object that shows a slide picture only has Shape. Undo / Redo: ⌘Z / Ctrl+Z.
- **Stage Message**: typed in Show Controls ▸ Stage; Show/Hide; optional flash [KB/PROTO]; also API
  `v1/stage/message` (GET/PUT/DELETE) [KB].
- Slide Destination "Stage Only": slides go to stage screens only, audience keeps the last audience
  content; red "Stage Only" indicator under the transport; ⌘0 toggles [KB].
- Storage: `Stage.Document` (layouts = slides), workspace `stage_layout_mappings` [PROTO].

### 4.11 Linked text / data links (complete source list) [KB/PROTO]

Text tab ▸ Linked Text sources (also Shape ▸ Fill sources where relevant):

| Source | Options |
|--------|---------|
| Ticker | text / RSS (title or title+description) / file; rate, loop, loop delay, delimiter |
| RSS Feed | URL, Title Only / Title and Description, delimiter |
| File Feed | .txt file path |
| Alternate Element Text | other element (by name); transform None / Remove Line Returns / One Word Per Line / One Character Per Line |
| Alternate Element Fill | other element's fill |
| Timer Text | timer, format, format string, colour triggers |
| Clock Text | format (date/time style, 24 h) |
| Chord Chart / ChordPro Chart | — |
| Output Screen | screen (Screen Preview) |
| Planning Center Live | theme, countdown type |
| Visibility Link | (see §3.2.3) |
| Slide Text | current/next slide; Text / Notes / Element Matching Name (name); preserve notes format; transform |
| Slide Image | current/next |
| Stage Message | flash, flash colour |
| Video Countdown / Audio Countdown | format, colour triggers, ignore looping, source |
| CCLI Text | copyright info |
| Group Name / Group Color | current, next slide, next group |
| Slide Label Text / Color | current/next |
| Presentation Notes ("Operator Notes") | — |
| Presentation (name) | presentation / announcement |
| Playlist Item | current, next, current header, next header, parent playlist; show arrangement |
| Auto Advance Time Remaining | presentation / announcement; format |
| Capture Status Text / Elapsed / Status Color | — |
| Slide Count | current, remaining, total |
| Playback Marker Text / Color | identifier + destination; name or time |
| Timecode Text / Status | — |
| Message Text | a message |
| Key/Value Text / Fill | key (for API-pushed values) |
| Zone | zone uuid/name (ProDisplay zones) |

### 4.12 Macros [KB/PROTO]

- Show Controls ▸ Macros ([M]): grid (large icons) or table (vertical list with assigned actions)
  views — buttons bottom-right [KB]. "+" new macro [KB].
- Right-click macro: Rename, Color, Change Icon (built-in or import), Add Action ▸, Edit Actions,
  Remove Actions, Move To / Add To collection, Trigger on Startup, Delete [KB/PROTO].
- Built-in macro icons [PROTO]: Default, 0–9, Arrow, Audio, Bell, Bulb, Cloud, Cupcake, Exclamation,
  Flask, Flower, Glasses, Hashtag, Hat, Heart, Megaphone, Message, Paperclip, Play, Slide, Star, Sun,
  Sunglasses, Target, Timer, Video Input, X-Clear, letters A–Z, Custom.
- Collections: "Default Collection" drop-down → Macro Collections menu with "+" [KB]; MIDI/DMX index
  is relative to the selected collection; "Select Macro Collection" command [KB].
- Add actions also by dragging from the Action Palette (View ▸ Action Palette) [KB].
- Trigger: click, drag onto slide (adds Macro action), slide/marker/calendar, communication device,
  API, Stream Deck, Network Link [KB].

### 4.13 Audio Bin [KB/PROTO]

- Playlists (left, folders allowed) with track count and total time, track list (right) with name, duration,
  artist; stereo level meters of what is playing [KB].
- Right-click ▸ Inspector… opens the Media Inspector on the track (§3.6) [KB].
- Per track: type **Tune** (music; cleared by "Music") vs **Sound Effect** (cleared by "Audio
  Effects") [KB/PROTO MediaActionAudioType]; playback behaviour Stop / Loop / Loop for count / Loop
  for time; next behaviour (none / next / random / first) [PROTO CompletionTargetType].
- Click track = play on Audio layer; transport "Audio" selector controls it.
- Audio playlist can be triggered as a whole by a slide action (drag playlist onto slide) [KB].
- Settings ▸ Advanced: what happens to audio when foreground media with audio plays (Ignore / Clear
  for all media / Clear if media has audio / Pause for all media / Pause if audio) — separately for
  presentation and announcements [PROTO AudioForegroundMediaBehavior].

### 4.14 Media playlists, video inputs, streams [KB/PROTO]

- Media Bin playlists: normal, folders, **Smart Playlist** (linked folder on disk; auto-updates;
  import behaviour background/foreground) [KB/PROTO FolderDirectory].
- Media playlists can be triggered as a whole from a slide (drag onto slide) [KB].
- **Video Inputs** playlist in Media Bin: one cue per configured input with custom thumbnail [KB].
- Video Input action (on Video Input layer) and Video Input slide object (on Slide layer) [KB].
- **Video/Audio Stream** (v22, HLS .m3u8 only): add via Add Media Action ▸ Video Stream / Audio
  Stream, or playlist "+" ▸ New Video Stream Item / New Audio Stream Item; Stream URL + Name; live
  validation shows kind (live / on-demand + duration) and blocks creation on error; plays on
  Media/Audio layer with normal transport (scrub only for on-demand) [KB/PROTO HlsStream].
- **AirCast receiver** (v18; AirPlay input; one instance; internal name, AirPlay display name,
  optional password, audio source) [KB]. OpenPresenter: P2 (UxPlay-style receiver plug-in).
- Supported files [INF]: video mov/mp4/m4v/mkv(?)/avi/wmv(win), ProRes, HAP, H.264/H.265, AV1 (v22.2
  [RN]); images jpg/png/gif/heic/tiff/bmp/webp/svg(?); audio mp3/aac/m4a/wav/aiff/flac(?).

### 4.15 Inputs settings (Settings ▸ Inputs) [KB/PROTO]

- **Video Inputs** tab: "+" Add Video Input / "−"; Name; Device drop-down (USB capture, SDI, NDI,
  Syphon, AirCast); mode (auto-detected or manual resolution/frame rate); eye toggles preview;
  thumbnail: camera icon (grab frame) / folder (custom image); audio Source (embedded auto / other
  input / No Audio Source); Delay (ms), Master Volume, channel levels, Routing; display colour;
  alpha type [KB/PROTO VideoInput].
- **Audio Inputs** tab: "+"/"−", Name, Mode **Off / On / Auto Off** (on except when foreground video
  with audio plays) **/ Auto On** (on when linked video inputs are live; Options → link inputs);
  Source; Delay; Master Volume; per-channel knobs (−60 to +6 dB; SDI 16 ch, NDI 8 ch); Routing;
  monitor (speaker) via Inspector output; **Audio Transition Duration** 0–10 s [KB/PROTO AudioInput].
- **NDI Input Discovery**: show local sources, receive groups, additional search IPs [KB/PROTO].
- **Add AirCast Receiver** [KB].

### 4.16 Audio settings & routing (Settings ▸ Audio) [KB/PROTO]

- Channel Count (OpenPresenter internal buses, up to 16; ≥4 recommended for streaming) [KB].
- **Inspector** output: "Listen on Main" default or a device [KB].
- **Main**: device, delay, volume, Channel Routing… [KB]; "None" allowed (when using SDI/NDI only).
- **SDI & NDI**: enable + routing + volume [KB].
- Routing window: rows = sources (OpenPresenter channels), columns = device channels; click cells; channel
  name editable; per-row **M** (mute) **S** (solo) **T** (test tone); top-left M (mute all) / S (clear
  solos); Mapping ▾ Auto (1:1) / Clear [KB/PROTO LogicalChannel].
- Media → internal channels default 1:1; per-cue matrix in Media Inspector ▸ Audio [KB].

### 4.17 Actions (cues) — complete list [PROTO ActionType + KB]

Added via right-click ▸ Add Action ▸, Action Palette drag, or drag of the object itself (§1.5). Every action
has: name, enabled flag, delay time, duration, label [PROTO]. Action editor pop-overs point at the
slide with an arrow [KB].

| Action | Parameters |
|--------|------------|
| Media (foreground/background image or video) | media, layer type, transition, effects, playback/end behaviour, loops, soft loop, markers, always retrigger |
| Audio | file, Tune/Sound, playback behaviour, loops |
| Video Input | input index, transition |
| Video Stream / Audio Stream (v22) | URL, name |
| Media Bin Playlist / Audio Bin Playlist | playlist (+ item, always retrigger) |
| Library Playlist | playlist item, select playlist |
| Presentation Document | presentation, arrangement, destination |
| Presentation Slide / Prop Slide | (the slide content itself) |
| Background | colour/gradient |
| Timer | timer, Start/Stop/Reset/Reset&Start/Stop&Reset/Increment, Set Configuration, increment |
| Clear | target layer (All, Audio, Background, Live Video, Prop, Slide, Logo, Messages, Audio Effects), destination presentation/announcements |
| Clear Group | group |
| Stage Layout | per-stage-screen layout, slide target (No Change / Stage Only / Stage + Audience) |
| Slide Destination | Stage Only / All |
| Prop | trigger (auto clear: enabled, follows duration, seconds) or clear |
| Mask | mask |
| Message | message, token values |
| Audience Look | look |
| Macro | macro |
| Audio Input | input, override mode (On/Off/Auto), override volume |
| Communication | device; MIDI Note On/Off (channel, note, velocity); GlobalCache (on/off/interval); GVG100 (fade to black / DSK toggle); Sony BVS (FTB, key on/off, DSK on/off); generic command (name/value/range) for RossTalk, AMP, CITP, VDCP, DMX |
| Transport Control | play / pause / jump to time |
| Capture | start (preset) / stop (alert before stopping) |
| Multi-screen, External Presentation (PowerPoint/Keynote link), Social Media (legacy) | — (import/compat only) |

Action Palette window (View ▸ Action Palette): searchable list of all action types grouped by
category, drag onto slides, macros, playback markers, calendar events, headers [KB/INF].

### 4.18 Effects [KB/PROTO]

- Effects apply to media cues, media fills, video inputs, layers (Media Inspector ▸ Effects) [KB].
- Effect = render id + name + category + variables (Int, Float, Double, Color, Direction (9-way),
  Grouping (char/word/line/all), Motion (none/grow/shrink/up/down), Motion Style
  (subtle/standard/dramatic)) [PROTO Effect]. Effect Presets (named stacks) [PROTO].
- OpenPresenter built-in set (P1, GLSL): Color Adjust (brightness/contrast/saturation/hue/gamma), Blur,
  Sharpen, Vignette, Sepia, Monochrome, Invert, Color Tint, Chroma Key, Luma Key, Pixelate, Posterize,
  Mirror, Kaleidoscope, Edge/Outline, Glow, Halftone, Bad TV/Scanlines, Zoom Blur, Motion Blur
  [INF — PP list not published; names are ours].
- Layer blend modes (27, Normal … Luminosity) and mattes (Alpha / Luma (inverted) / White) exist in
  the schema [PROTO Layer.BlendMode, Blending.Matte]; expose in Media Inspector advanced (P2).

### 4.19 Themes / templates [KB/PROTO]

- Theme = document of theme slides (`Template.Document` → `Template.Slide{base_slide, name,
  actions}`) [PROTO]. Theme slides may carry media actions (applied on Media layer) [KB].
- Toolbar Theme popover applies a theme slide to the selected presentation (all slides) or to
  selected slides (right-click ▸ Theme ▸); image icon toggles applying media actions [KB].
- Mapping rule [INF]: theme text boxes map to slide text boxes by order/name; slide text content is
  kept, styling/geometry from the theme; "special" runs preserved [KB].
- Alternate theme per screen in Looks restyles live text without changing the presentation [KB].
- Bible and Messages use themes for layout [KB]. Library-wide apply supported [KB "entire libraries"].
- Bundled theme "Bright Side" (v22) with text animations — OpenPresenter ships its own original themes.

### 4.20 Timecode, Calendar, Capture

**Timecode** (View ▸ Timecode) [KB]: gear → audio input device, channel, format (LTC 24/25/29.97df/30
[INF]), offset; speaker = listen test. Choose a playlist to chase; each presentation's timeline start
offset (HH:MM:SS:FF) determines when it fires; status "Playing" / "Stopped" / click → "Not Engaged"
(ignore timecode) [KB]. Playlist timing type None / Timecode / Time of Day [PROTO].

**Calendar** (View ▸ Calendar, ⌃⌥C) [KB/PROTO]: "Enable Calendar" checkbox top-left; event list; Add;
event: name, description, date/time; Repeat (days of week, end date, excluded dates); actions:
playlist / playlist item, macros, capture, any macro-able action; **Test** button fires now; footer:
toggle showing recurring instances; current vs upcoming. Contextual Calendar menu (§2.8).

**Capture** (Screens ▸ Capture Settings…, toolbar Live) [KB/PROTO]: Preset ▾ (Save As…); Source (one
screen); Destination **Disk** (Save To, container MOV/MP4, codec Automatic/H.264/H.265 (+software)/
ProRes 422 Proxy/LT/422/HQ/4444/4444 XQ/HAP/HAP Alpha/HAP Q/HAP Q Alpha/Notch) · **RTMP** (Address,
Key, Encoding resolution & fps & bitrates, Save Local Copy + Save To, Audio channel map) · **Resi**
(destination group, encoder profile); Resolution (presets/custom), Frame Rate (23.98/24/25/29.97/30/
50/59.94/60); Start Capture / Stop Capture; indicator colours green/yellow/red [KB/PROTO Recording].
OpenPresenter: Disk + RTMP via FFmpeg (P1), Resi (no).

### 4.21 Planning Center, CCLI, SongSelect, MultiTracks (House of Worship) [KB/PROTO]

Gate: Settings ▸ General ▸ **Show House of Worship Integrations** (also asked in first-run
"Welcome" window). Off hides Bibles, SongSelect, MultiTracks, Planning Center, copyright display,
Bible toolbar button [KB].

**Planning Center** (Settings ▸ Integrations ▸ Planning Center; log in) options [KB]:
Automatically Check for Plan Updates · Match Songs/Presentations in Library (by Title or CCLI #) ·
Show Historical Service Plans · Make Arrangements From Sequences · Automatically Upload Presentations
and Media · Automatically Download Presentations and Media (first .pro for songs, first media for
media items; most recent attachment) · Download Library.
Planning Center playlist: Library "+" ▸ Planning Center Service → plan browser (service types,
folders, Refresh, Select) [KB]. Items: linked (normal presentation + second title bar with PCO name +
Unlink), unlinked (drop zone + four buttons: Add attachment from PCO (Attachment Manager), Create New
Presentation, Import File, Search to Link (Library/SongSelect/MultiTracks → Link / Import and Link);
Cancel → "Link…") [KB]. Headers non-editable; "Update Available" banner; Hide Item / Unhide;
Convert to Standard Playlist (irreversible) [KB]. PCO Live window (View ▸ Planning Center): plan
picker, Take Control, prev/next, chat, floating window [KB].
OpenPresenter: implement PCO via public API OAuth (P2).

**CCLI copyright display** (Settings ▸ General, bottom) [KB/PROTO CCLIDocument]: Enable Copyright
Display; display on First Slide / Last Slide / First and Last / All Slides; CCLI License number;
Edit Layout (tokens: Text, Artist, Author, Publisher, Title, Copyright Year, License Number, Song
Number; reorder); Edit Template (theme slide for position/appearance).

**SongSelect** (Quick Search ▸ CCLI source): login, search by title or song number, preview few lines,
Import (Enter) [KB]. **MultiTracks** (Quick Search 3rd source): lyrics, chords, automation, 1/2/4
lines per slide, key [KB]. OpenPresenter: P2 (requires partner agreements) — design the Quick Search source
plug-in interface now.

### 4.22 Preferences / Settings window (every tab) [KB/PROTO]

Sidebar-tab window (left list, right pane). Tabs in order [KB/INF]:

1. **General** [KB/PROTO]: Show House of Worship Integrations; Send crash reports; Send anonymous
   analytics; Preferred Language (restart; languages: English, Spanish, Portuguese, French, German,
   Korean, Norwegian, Czech, Simplified Chinese, Russian) [KB]; Copyright Display block (§4.21);
   workspace switcher / join Cloud workspace [KB]. (Logo option removed in v22 [RN].)
2. **Account** [KB]: sign in/out, organisation, seat type (Presenter / Cloud Editor / Local Editor;
   counts available), ProContent account (Free/Premium, Manage Account). OpenPresenter: no seats; keep panel
   for optional cloud sync account (P2).
3. **Screens** [KB/PROTO]: Enable screens at launch; Show Performance Statistics On Screen; Ignore
   Background Colors; Clock source; Show Keynote and PowerPoint (legacy); Disable Blackmagic sync
   groups; Use DirectX rendering (Windows); Rendering ▸ **Bit Depth** Normal (8-bit) / Enhanced
   (10-bit) (restart; required for HDR) [KB]; HDR brightness calibration [KB].
4. **Import** [KB/PROTO]: Scaling — Foreground (default Scale to Fit), Background (default Stretch to
   Fill), each with blur option; Image — layer (fg/bg), Duration None / Time / Random (min–max), next
   behaviour; Video — layer, playback Stop/Loop, end behaviour, next behaviour; Audio — playback
   Stop/Loop, next (play next track); v22.2: Overwrite same-name media/presentations instead of
   numbered duplicates; PowerPoint: import slide backgrounds yes/no [RN].
5. **Media** [KB]: Manage Media Automatically (copy into workspace Media Assets; always on for Cloud);
   Clean Up Media → confirm "Delete Unlinked Media" (moves to Trash); v22.2 automatic cleanup [RN];
   (≤ v21: Relink Missing Media Using Alternative Paths + search paths list [KB/PROTO SearchPaths]).
6. **Audio** (§4.16).
7. **Inputs** (§4.15).
8. **Devices** (formerly Communications) [KB]: device list, "+" (DMX, MIDI, AMP, CITP, GlobalCache,
   GVG100, RossTalk, Sony BVS, Sony BVW, VDCP; Windows: MIDI only), **MIDI Map**, **DMX Map**;
   per device: name, hardware, Auto Reconnect, Connect/Disconnect (green line when connected). MIDI:
   sources (in) / destinations (out), map with base note + Auto Fill (0–99 start), last-received
   readout; DMX/Art-Net: via adapter, address, port, base address 1–499, 17-channel fixture map (§4.25).
9. **Network** [KB/PROTO]: Enable Network; Network Name; Port; IP shown; **TCP/IP** enable + port
   [KB]; **ProPresenter Remote** enable, Controller (password), Observer (password); **Stage App**
   enable + password; **Network Link** enable + group management (add connection, discovered
   computers, manual IP/port, create/join group, members list); **NDI** preferred network adapter
   (v22.2) [RN]; **API Documentation** button [KB].
10. **Integrations** [KB]: Planning Center, SongSelect (CCLI login), MultiTracks, Resi, Amazing (v22).
11. **Groups** [PROTO/INF]: global groups (name, colour, hot key) and labels (name, colour) editor.
12. **Advanced** [PROTO]: Suppress auto-start (don't auto-trigger startup macros/playlists);
    Presentation audio behaviour & Announcement audio behaviour (§4.13); support files path.
13. **Updates** [KB/PROTO]: Installed Version + date, View Release Notes…, Notify when available,
    Update channel Production / Beta [KB "How to Get Beta Updates"].

Key Mappings window (app menu) [KB/PROTO KeyMapping]: table Command | Shortcut; filter buttons
**Customized** and **Conflicts**; double-click a cell, press modifiers+key, Enter to save; default
shown at the bottom; targets: any menu item, clear groups, cues, groups, macros, props, timers;
inputs: computer keyboard or MIDI note (channel/pitch/velocity); separate macOS/Windows maps.

### 4.23 Library management & storage [KB/PROTO/FIX]

- Multiple libraries; presentations from any library may be used in any playlist [KB].
- Library items: `.pro` files. **Format = binary protobuf `rv.data.Presentation`** (decodes with our
  `proto/` schema; fixtures written by 7.16.2) [FIX]. Slides are `cues[]` with a
  `ACTION_TYPE_PRESENTATION_SLIDE` action holding `PresentationSlide{base_slide: Slide{elements[],
  size, background_color}, notes, chord_chart, transition}`; text is RTF bytes in
  `Graphics.Text.rtf_data` plus structured `attributes` [FIX/PROTO]. Groups = `cue_groups[]`;
  arrangements reference group UUIDs; `application_info` records writer version [FIX].
- Must round-trip unknown fields (protobuf preserves them) so files stay readable by the original.
- v22 storage: one folder per workspace — macOS `~/Library/Application Support/RenewedVision/
  ProPresenter/Workspaces/`, Windows `%APPDATA%\RenewedVision\ProPresenter\Workspaces` [KB]; cannot
  live on network/cloud-sync folders [KB]. Pre-v22: `~/Documents/ProPresenter/Libraries/<lib>/*.pro`
  + Application Support configuration [INF]. OpenPresenter: own workspace root
  (`~/.local/share/OpenPresenter/Workspaces/<uuid>/`) with the same internal document types; importer for both
  PP layouts.
- Workspace-level documents [PROTO]: ProPresenterWorkspace (screens, looks, masks, inputs, stage
  mappings, audio, capture), PlaylistDocument (type Presentation/Media/Audio; root playlist tree,
  tags, live video playlist, downloads), MacrosDocument, PropDocument, MessageDocument,
  TimersDocument, Stage.Document, ClearGroupsDocument, CCLIDocument, Calendar, KeyMappingDocument,
  Template.Document (themes), ProGroupsDocument / ProLabelsDocument, Preferences, effect & transition
  presets. Each has a `*Local*` companion for machine-specific state (expanded nodes, local timer
  values, local screens) [PROTO].
- Media paths stored as root + relative path (user Movies/Videos, Documents, etc.) so files relink
  across machines/OS [KB/PROTO URL.LocalRelativePath].
- Import formats [INF/RN]: ProPresenter 6 `.pro6` (XML; fixtures in tests/fixtures/pro6), ProPresenter
  4/5, PowerPoint .pptx (v21 importer, optional backgrounds), Keynote (macOS), plain text/RTF/DOCX
  (lyrics split on blank lines), ChordPro, SongSelect .usr/.txt, OpenLyrics XML (OpenPresenter extra).
- Export [INF]: presentation `.pro`, bundles (`.probundle` = zip of .pro + media), playlist
  (`.proplaylist` = zip of playlist doc + presentations + media), PDF/print, text.
- Missing media warning: yellow ⚠ on slide; relink dialog [KB].
- Autosave, no Save command; macOS "Ask to keep changes" prompt is OS behaviour [KB].
- Cloud workspaces (v22, near-real-time sync, Presenter/Cloud Editor seats, Status popover shows
  sync) [KB/RN] — OpenPresenter P2 (optional self-hosted sync).

### 4.24 Playlist types and item types [KB/PROTO]

| Playlist type [PROTO Playlist.Type] | Notes |
|---|---|
| Playlist | normal ordered list |
| Group (folder) | contains playlists |
| Smart | linked folder (media bin) |
| Planning Center | `pco_plan` link data |
| Provider | external content provider (Amazing v22) |
| Template | saved via "Save as Playlist Template", used by "New Playlist from Template" [KB] |

| Item type [PROTO PlaylistItem.ItemType] | Behaviour |
|---|---|
| Presentation | path + arrangement + destination + user music key |
| Header | name, colour, actions (timer start/stop/reset/configure; "Trigger" button) [KB] |
| Cue (media/audio/stream/action cue) | standalone cue |
| Placeholder | empty slot to fill later; may hold linked data [KB] |
| Planning Center | PCO plan item + linked data |
| (hidden flag) | PCO hidden items [KB] |

Playlist also stores: tags (colour + name), hot key, timecode enabled, timing (None / Timecode / Time
of Day), trigger on startup, targeted layer [PROTO]. "Viewing My Full Playlist" = View ▸ Continuous
Playlist, on by default: the slide view shows every item of the playlist one after another (§1.5) [KB].

### 4.25 Remote control, network and API [KB/PROTO]

- **HTTP REST API v1** (Settings ▸ Network: enable + port; docs via "API Documentation") [KB].
  Endpoint families [PROTO proApiV1*.proto]: announcement, audio (playlists, focused, trigger),
  capture (status, start/stop, settings, encodings), clear (layer/{layer}, groups CRUD + trigger),
  global groups, library (list, items, trigger), looks (CRUD, current), macros (CRUD, collections,
  trigger), masks, media (playlists, focused, trigger, thumbnails), messages (CRUD, trigger, clear),
  miscellaneous (find my mouse), playlist (CRUD, active, focused, next/previous, trigger), presentation
  (active, focused, slide index, chord chart, thumbnails, trigger cue, timeline
  play/pause/rewind), preroll, props (CRUD, trigger, clear), stage (message GET/PUT/DELETE, layouts,
  screens layout map), status (layers, slide current/next, audience/stage screens on/off, screens),
  themes, timers (CRUD, start/stop/reset/increment, system time, video countdown), transport
  ({layer}: play, pause, skip_backward, skip_forward, go_to_end, time GET/PUT, auto_advance,
  current media), trigger (next, previous, cue index, media/audio next/previous), video inputs.
  Streaming GETs with `?chunked=true` [INF]. OpenPresenter: implement the same URL set (P1), JSON shapes per
  proto messages.
- **TCP/IP API** [KB]: one JSON object per line terminated by CRLF; request `{"url","method"?,"body"?,
  "chunked"?}` (method defaults GET, POST if body); response `{"url","data"}` or `{"url","error"}`;
  204 → no response; chunked → one line per update.
- **Remote app protocol**: ProPresenter Remote (v20+) uses the v1 API; Classic remote used legacy
  websocket "Pro Remote" protocol (controller/observer passwords) [KB/PROTO]. OpenPresenter: web remote first.
- **Web Control** (≈ ProPresenter Control, View ▸ ProPresenter Control) [KB]: page with Looks,
  Macros, Audio transport, Audio playlists, System time, Capture, Screen toggles, Library playlist
  (view only), Timers, Messages, Announcement transport, etc. Not customisable.
- **Stage App** (stage display client with password) [PROTO].
- **Network Link** [KB]: peer group (no master); index-based mirroring of: library/playlist selection,
  slide triggers, media/audio bin triggers, timers config & control, messages (token values, not
  themes), props, macros, stage layouts. Go To Next timers do not propagate. Reordering show controls
  breaks index parity.
- **MIDI map** (index commands: notes for next/prev/clear…; select by note+velocity, e.g. playlist
  = note 18 velocity N, item = note 19 velocity N, prop = note 25 velocity N, toggles) [KB].
- **DMX/Art-Net fixture** (macOS; base address 1–499, no sACN) [KB]: ch1 Library Playlist, ch2
  Playlist Item, ch3 Media Playlist, ch4 Audio Playlist, ch5 Trigger Cue, ch6 Media Cue, ch7 Prop,
  ch8 Prop Collection, ch9 Macro, ch10 Macro Collection, ch11 Audio Cue, ch12 Set Transition, ch13
  Transition Duration, ch14 Start Timer, ch15 Stop Timer, ch16 Reset Timer (all value = index 1–255);
  ch17 control: 1–5 Clear All, 6–10 Clear Slide, 11–15 Clear Media, 16–20 Clear Messages, 21–25 Clear
  Props, 26–30 Clear Audio, 31–35 Clear Logo, 36–40 Transport Beginning, 41–45 Play, 46–50 Pause,
  51–55 Toggle Play/Pause, 56–60 Previous Cue, 61–65 Next Cue, 66–70 Start Timeline, 71–75 Stop
  Timeline, 76–80 Timeline Beginning.
- **Stream Deck** plug-in (uses API) [KB]. OpenPresenter: document API so Companion/Stream Deck plug-ins work.

### 4.26 Test patterns (View ▸ Test Patterns) [KB/PROTO]

Patterns: Audio Video Sync, Blend Grid (grid, circles, lines, invert, spacing), Color Bars, Focus,
Greyscale, Lines, Logo Bounce (OpenPresenter: own logo-less bouncing square), Radar, Solid Color (black,
white, custom, intensity), Text. Target screen selector; properties panel per pattern [KB/PROTO].

### 4.27 Misc

- **Quick Search** window (⌘F): source switch (Libraries / SongSelect / MultiTracks), results list
  (alphabetical), preview pane Text view / Grid view, drag result into playlist, ⌘Enter add to
  selected playlist [KB].
- **Warning signs** [KB]: yellow ⚠ on presentation title (size mismatch), editor Presentation tab
  (same), on slide (missing media → relink; text overflow → grow box).
- **Find My Mouse** ⌥M [KB].
- **Download Manager** (ProContent, Bibles) [KB].
- **Notifications** feed [KB].
- **Language**: follows OS; Windows override in General [KB].

---

## 5. Keyboard shortcuts — Show mode

All are remappable in Key Mappings (§4.22). Columns: macOS / Windows (Linux = Windows column).

### 5.1 Slide navigation

| Action | macOS | Windows/Linux | Source |
|--------|-------|---------------|--------|
| Next slide | → | → | [KB] |
| Previous slide | ← | ← | [KB] |
| Next slide (clicker / alt) | Space, Page Down | Space, Page Down | [RV] Space; [INF] PgDn (presentation clickers send PgDn/PgUp) |
| Previous slide (clicker / alt) | Page Up | Page Up | [INF] |
| Select next / previous playlist item (or library presentation when a library is selected), without triggering it; → or Space then starts it at its first slide | ↓ / ↑ | ↓ / ↑ | [RV] Renewed Vision, "Volunteer Operator's Guide to ProPresenter 7": "use the up and down arrows to switch between different items in your playlist or library". The KB shortcut table has no ↑/↓ row. |
| Next background (next cue in active media playlist) | ⌘→ | Alt+→ | [KB] |
| Previous background | ⌘← | Alt+← | [KB] |
| Jump to group by hot key | group's key (e.g. C = Chorus) | same | [PROTO/INF] |
| Trigger slide / cue by hot key | assigned key | same | [PROTO/INF] |
| Go to a slide by number: digits, then Return, in arrangement order of the selected presentation. The number is dropped after about 2 s, by Esc or by any other key; out of range does nothing; a digit assigned as a hot key keeps its own job | 1 2 Return | 1 2 Enter | [KB]; timeout [EST] |
| Trigger selected item (focused slide/cue) | Return | Enter | [INF] |
| Move selection without triggering | ⌥+arrows in slide grid | Alt+arrows | [INF] |
| Show Triggered Presentation | ⌘L | Ctrl+L | [KB] |
| Show Triggered Announcements | ⇧⌘L | Ctrl+Shift+L | [KB] |
| Reveal in Library | ⌥⌘L | Ctrl+Alt+L | [KB] |
| Toggle Stage-Only slide destination | ⌘0 | Ctrl+0 | [KB] |
| Peek Easy View (hold) | ~ | ~ | [KB] |

### 5.2 Clear keys

| Key | Action | Source |
|-----|--------|--------|
| F1 | Clear All (default clear group) | [KB] |
| F2 | Clear Slide | [KB] |
| F3 | Clear Media | [KB] |
| F4 | Clear Props | [KB] |
| F5 | Clear Audio | [KB] |
| F6 | Clear Messages | [KB] |
| F7 | Clear Announcements | [KB] |
| (unassigned by default) | Clear Live Video, each custom clear group | [INF] |

### 5.3 Screens & windows

| Action | macOS | Windows/Linux |
|--------|-------|---------------|
| Toggle audience screens | ⌘1 | Ctrl+1 [KB] |
| Toggle stage screens | ⌘2 | Ctrl+2 [KB] |
| Edit Looks | ⇧⌘1 | Ctrl+Shift+1 [KB] |
| Edit stage layouts | ⌘4 | Ctrl+4 [KB] |
| Configure Screens | ⌥⌘1 | Ctrl+Alt+1 [KB] |
| Find My Mouse | ⌥M | Alt+M [KB] |
| Settings | ⌘, | Ctrl+, [KB] |

### 5.4 Mode & panel switching

| Action | macOS | Windows/Linux |
|--------|-------|---------------|
| Show / Edit / Reflow | ⌃S / ⌃E / ⌃R | Ctrl+S / Ctrl+E / Ctrl+R [KB] |
| Bible | ⌃B | Ctrl+Alt+B [KB] |
| Timers / Messages / Props | ⌃C / ⌃M / ⌃P | Ctrl+Shift+C / Ctrl+M / Ctrl+Shift+P [KB] |
| Stage (show controls) | ⇧⌘S | Alt+S [KB] |
| Media Bin / ProContent | ⌃V / ⌃⇧R | Ctrl+Shift+V / Ctrl+Shift+R [KB] |
| Calendar / Action Palette | ⌃⌥C / ⌃⇧C | Ctrl+Alt+C / Alt+C [KB] |
| Planning Center | ⌃⇧P | Ctrl+Alt+P [KB] |
| Quick Search | ⌘F | Ctrl+F [KB] |
| Add search result to playlist | ⌘Return | Ctrl+Enter [KB] |

Conflict note: on Windows/Linux Ctrl+S is "Show mode", NOT Save (autosave app) [KB]; Ctrl+C in a
text field still copies — panel shortcuts only fire when focus is not in an editable field (OpenPresenter
rule; PP uses Ctrl+Shift+C for Timers on Windows precisely to avoid this [KB]).

### 5.5 Editing shortcuts used from Show mode

| Action | macOS | Windows/Linux |
|--------|-------|---------------|
| New slide | ⇧⌘N | Ctrl+Shift+N [KB] |
| New presentation | ⌘N | Ctrl+N [KB] |
| Select all slides / none | ⌘A / ⇧⌘D | Ctrl+A / Ctrl+Shift+D [KB] |
| Add slide to selection / select range | ⌘click / ⇧click | Ctrl+click / Shift+click [KB] |
| Duplicate slide/item | ⌘D | Ctrl+D [KB] |
| Delete slide/item | Delete | Delete [KB] |
| Undo / Redo | ⌘Z / ⇧⌘Z | Ctrl+Z / Ctrl+Y [KB] |
| Copy / Paste text style | ⌥⌘C / ⌥⌘V | Alt+Ctrl+C / Alt+Shift+V [KB] |
| Import file | ⇧⌘I | Ctrl+Shift+I [KB] |
| Reflow: insert slide break | ⌥Return | Alt+Enter [KB mac; INF win] |

### 5.6 Focus & keyboard model (OpenPresenter implementation rules) [INF]

1. Global live-control shortcuts (arrows, space, F-keys, hot keys) work whenever the main window is
   key and focus is not in a text input. Text inputs swallow them.
2. Arrow keys inside lists (library, playlist, media bin) move list selection only when that list
   has keyboard focus (indicated by accent focus ring); otherwise they drive slides.
3. Hot keys are single keys without modifiers; they are disabled in Edit/Reflow modes.
4. MIDI-mapped commands and API calls bypass focus rules.
5. Every shortcut is a `KeyMapping` entry; menus display the current mapping.

---

## 6. Implementation checklist (prioritised)

Legend: **P0** = needed for a usable first release ("can run a Sunday service with lyrics, media and
two screens"); **P1** = parity features most users rely on; **P2** = advanced / partner integrations.
Each line names the spec section.

### 6.1 P0 — core

Data & files
- [ ] P0 Protobuf model from `proto/` (generate C++ with protoc; wrap in QObject models) — §4.23
- [ ] P0 Read/write `.pro` (rv.data.Presentation), preserve unknown fields, round-trip tests on
      `tests/fixtures/pro7/*.pro` — §4.23
- [ ] P0 RTF ⇄ rich text bridge for `Graphics.Text.rtf_data` (+ keep `attributes` in sync) — §3.2.2
- [ ] P0 Workspace folder: libraries, playlists (PlaylistDocument), media assets, autosave — §4.23
- [ ] P0 Media path root+relative resolution, missing-media detection & relink dialog — §4.23, §4.27
- [ ] P0 Import plain text / lyrics (blank-line split) and `.pro6` XML — §4.23

Main window (Show mode)
- [ ] P0 Window shell: toolbar, left outline+detail, centre slide view, right preview/clear/transport,
      show-controls dock, Media Bin; splitters persist — §1.1–1.8
- [ ] P0 Dark theme tokens & typography — §1.9
- [ ] P0 Library list, playlists (create/rename/delete/reorder, drag from library), headers,
      placeholders — §1.3, §4.24
- [ ] P0 Slide grid with thumbnails, group colour label bars, live (orange) & selected outlines,
      size slider — §1.5
- [ ] P0 Groups (assign, colour), Master arrangement + custom arrangements & token editor — §3.1.1
- [ ] P0 Slide triggering, next/previous across arrangement, playlist continuation — §3.1
- [ ] P0 Disable/enable slide, Go To Next timer + loop to first — §3.1.4
- [ ] P0 Global slide transition (Cut/Dissolve 0.1–5 s) and global media transition — §3.7

Rendering & outputs
- [ ] P0 Render engine (Qt Quick scene graph / RHI) composing the fixed layer stack per screen — §4.2
- [ ] P0 Screens config: audience + stage, system displays (fullscreen per display), placeholder
      screens, rename/delete, screen colour — §4.1
- [ ] P0 Audience/Stage toggles (⌘1/⌘2) with status dots — §1.2
- [ ] P0 Preview with screen drop-down — §1.6
- [ ] P0 Looks (one default look; per-screen layer checkboxes) — §4.3
- [ ] P0 Clear buttons (Clear All + per layer), F1–F7 — §1.6, §5.2

Media & audio
- [ ] P0 Media Bin: playlists, import (drag/drop + "+"), grid, filter, trigger background/foreground
      — §1.8
- [ ] P0 Video playback (QtMultimedia/FFmpeg backend), images, loop/stop, end behaviours, scaling
      Fit/Fill/Stretch — §3.6
- [ ] P0 Media action on slides; drag media onto slides — §1.5, §4.17
- [ ] P0 Audio Bin basic (play/stop/loop, transport) — §4.13
- [ ] P0 Transport controls (play/pause/±15 s/scrub, presentation & audio) — §1.6

Editing
- [ ] P0 Edit mode shell: navigator, object list, canvas with move/resize/rotate handles, snapping — §3.2.1
- [ ] P0 Text tab: font, size, colour, B/I/U, alignment H/V, scaling modes, margins, line spacing,
      stroke, shadow, capitalization — §3.2.2
- [ ] P0 Shape tab: geometry, rectangle/rounded/ellipse, fill colour/media, stroke, shadow, opacity — §3.2.3
- [ ] P0 Slide & Presentation tabs: background colour, size — §3.2.5–3.2.6
- [ ] P0 Slide notes — §3.1.2
- [ ] P0 Reflow mode (split/merge/line breaks) — §3.3
- [ ] P0 Undo/redo everywhere (QUndoStack per document) — §2.3

Show controls
- [ ] P0 Timers (3 types, overrun, start/stop/reset) — §4.9
- [ ] P0 Messages with text + timer tokens, theme, show/hide — §4.8
- [ ] P0 Stage layouts: Current/Next slide text, clock, timer, stage message; assign to stage screen — §4.10

Shell
- [ ] P0 Full menu bar per §2 with shortcuts; Settings window tabs General, Screens, Import, Media,
      Audio (device + volume), Groups — §2, §4.22
- [ ] P0 Key mapping registry (all actions as commands; defaults per §5) — §4.22, §5

### 6.2 P1 — parity

- [ ] P1 Themes: Theme Editor, apply to presentation/slides/library, alternate theme in Looks,
      special-run preservation — §4.19
- [ ] P1 Table view & Easy view + options popovers; Slides by Group — §1.5
- [ ] P1 Labels; hot keys for groups/slides — §3.1.1, §3.1.3
- [ ] P1 Full Text tab (lists, underline styles, line background, line transforms, text fills:
      gradient, cut-out, media fill, background blur/invert; scrolling text; linked text) — §3.2.2
- [ ] P1 Full Shape tab (all shapes, gradients, feather, flip, visibility conditions) — §3.2.3
- [ ] P1 Builds (build in/out, start modes, delivery by bullet/underline, build order) — §3.2.4
- [ ] P1 Advanced Transitions window, favorites, presentation/slide/cue-level transitions — §3.7
- [ ] P1 Text animations (character/word/line grouping, motion, style) — §3.2.4
- [ ] P1 Media Inspector all tabs (properties, crop, rotation, in/out, fades, re-trigger, audio
      routing, effects, playback markers with actions) — §3.6
- [ ] P1 Effects (GLSL set) + presets — §4.18
- [ ] P1 Announcements layer + destination switch + independent transport — §4.6
- [ ] P1 Props (editor, collections, auto clear, transition) — §4.7
- [ ] P1 Macros (collections, icons, colours, all actions, trigger on startup) — §4.12
- [ ] P1 Action system complete (§4.17) + Action Palette window
- [ ] P1 Clear Groups window (icons, tint, elements, timeline stop) — §4.4
- [ ] P1 Looks editor complete (multiple presets, look transition, identify, mask row) — §4.3
- [ ] P1 Masks editor & mask layer — §4.5
- [ ] P1 Stage editor complete (all stage objects, data links, visibility, presets, Show button,
      stage layout action, Stage Only destination) — §4.10, §4.11
- [ ] P1 Timer formats & colour triggers, video/audio countdowns, header timer actions — §4.9
- [ ] P1 Timeline (record, tracks, edit, loop) — §3.1.5
- [ ] P1 Bible module with open Bible formats, multi-translation, slide options, save/copy — §3.4
- [ ] P1 CCLI fields editor + copyright display settings — §3.2.7, §4.21
- [ ] P1 Quick Search window (libraries; plug-in sources) — §4.27
- [ ] P1 Mirror / Grouped screens, windowed outputs, disable screen, colour adjustment, corner pin — §4.1
- [ ] P1 NDI output & NDI input (NDI SDK runtime, optional) — §4.1, §4.15
- [ ] P1 Video inputs (V4L2 / PipeWire camera via QtMultimedia), audio inputs with modes — §4.15
- [ ] P1 Audio engine: N internal channels, routing matrices, mute/solo/tone, main + monitor out,
      Tune vs Sound Effect, audio-behaviour-on-foreground-media setting — §4.13, §4.16
- [ ] P1 Smart playlists (folder watch) and media/audio playlist actions — §4.14
- [ ] P1 HTTP API v1 + TCP/IP JSON-line API + API docs page — §4.25
- [ ] P1 Web Control page (served by the API server) — §4.25
- [ ] P1 Capture: record to disk + RTMP via FFmpeg, presets, status indicator — §4.20
- [ ] P1 Calendar scheduling — §4.20
- [ ] P1 MIDI device (ALSA/CoreMIDI/WinMM via RtMidi) in/out, MIDI map, MIDI note actions — §4.22, §4.25
- [ ] P1 Playlist templates; print/export PDF; bundle import/export — §4.24, §4.23
- [ ] P1 PowerPoint (.pptx) import with/without backgrounds — §4.23
- [ ] P1 Test patterns — §4.26
- [ ] P1 Warning indicators (size mismatch, missing media, overflow) — §4.27
- [ ] P1 Settings: Inputs, Devices (MIDI), Network, Advanced, Updates; Key Mappings window with
      Customized/Conflicts filters — §4.22
- [ ] P1 Localisation (Qt Linguist; EN, ES, PT, FR, DE, KO, NB, CS, ZH-Hans, RU + CA) — §4.27

### 6.3 P2 — advanced / integrations

- [ ] P2 Edge blending (linear/cubic/quadratic, radius, intensity, black level) — §4.1
- [ ] P2 HDR output (10-bit, PQ/HLG) & bit depth setting — §4.1, §4.22
- [ ] P2 Alpha key outputs (straight/premultiplied; NDI alpha; DeckLink key/fill) — §4.1
- [ ] P2 SDI (DeckLink SDK) in/out, AJA — §4.1
- [ ] P2 Virtual outputs (Syphon on macOS, Spout on Windows, PipeWire on Linux) — §4.1
- [ ] P2 Network Link (peer group, index-based sync) — §4.25
- [ ] P2 DMX / Art-Net fixture (17 channels) and other devices (GlobalCache, RossTalk, AMP, CITP,
      GVG100, Sony BVS/BVW, VDCP) — §4.25
- [ ] P2 Timecode (LTC decode from audio input) chasing playlists — §4.20
- [ ] P2 Planning Center integration (plans → playlists, linking, uploads, PCO Live) — §4.21
- [ ] P2 SongSelect / MultiTracks search sources (subject to partner terms) — §4.21
- [ ] P2 HLS video/audio stream items & actions — §4.14
- [ ] P2 AirPlay receiver input — §4.14
- [ ] P2 Stickers (own animated asset pack) — §3.2.8
- [ ] P2 Content store pane (own/free content feeds) in Media Bin — §1.2
- [ ] P2 Cloud/shared workspaces & seat model (self-hosted sync) — §4.23
- [ ] P2 Layer blend modes & mattes in UI — §4.18
- [ ] P2 Remote mobile app (beyond web control); Stream Deck/Companion module docs — §4.25
- [ ] P2 Resi streaming (no) / ProDisplay export (no; not applicable)

### 6.4 Acceptance scenarios (use as end-to-end tests)

1. Open `tests/fixtures/pro7/Amazing Grace.pro`, see groups Verse 1–3 + Ending with correct colours
   and slide text; save without changes → byte-identical or semantically identical protobuf.
2. Build a playlist with header, two songs, a video cue; run it with arrows across items; F1 clears.
3. Two audience screens: Look A shows slide+media on screen 1 and slide-only with alternate lower-third
   theme on screen 2; switch to Look B via a slide action; look dissolves over its duration.
4. Stage screen shows Current/Next text, a countdown with colour triggers and a stage message.
5. Message "Service starts in {Countdown}" with timer token auto-clears when the timer expires.
6. Announcement loop on screen 3 while lyrics run on screen 1; clearing slide (F2) does not clear
   announcements; F7 does.
7. Macro "Clear to Logo" = Clear Group "Clear All" + Prop "Logo" (v22 replacement workflow) [KB].
8. API: `GET v1/status/slide` returns current/next text; TCP line `{"url":"v1/stage/message",
   "method":"PUT","body":"Hi"}` sets the stage message.

---

## 7. Open questions / to verify on a real ProPresenter 22 install

1. Exact default order and glyphs of the Show Controls tabs (doc lists Audio, Stage, Timers,
   Messages, Props, Macros; confirm).
2. Exact item list of File ▸ Import / Export submenus and the Workspaces menu location in v22.
3. Whether Space advances slides by default in v22 (long-standing behaviour; not in the KB table).
4. Exact Settings tab list/order in v22 (Groups and Advanced tab names inferred from schema).
5. The semantics of `ClearGroup.clear_presentation_next_slide`.
6. Full transitions and effects catalogues (names/parameters) — not published.
7. Precise colours/sizes: sample screenshots with a colour picker and replace all [EST] values.
8. v22 workspace folder internal file names (map each proto document to a file name) for direct
   workspace import.
9. Text-box-to-theme mapping rule when counts differ (order vs name).
10. Whether "Slides by Group" in Grid view also adds group headers in Easy view.

## 8. Sources

- Renewed Vision Help Center, 242 articles (API dump 2026-12-20), notably: Understanding The
  ProPresenter User Interface; Keyboard Shortcuts in ProPresenter; Slide View Options; Custom Key
  Mapping; Screen Configuration; ProPresenter Output Layers; Using Looks…; Using Look Transitions;
  Using Clear Groups; How to Clear To A Logo; Using Macros; Setting up Timers; How to Create a
  Countdown for an Audience Screen; Using Timers on Stage Screens; Using a Stage Screen to its Full
  Potential; What are Show Controls?; The Announcement Layer; Themes in ProPresenter; Guide to Using
  Themes; Guide to Using Transitions; What is the Media Inspector; Media Bin Overview; Media Scaling
  Options; Media Import Presets; Using Bibles; How to Use Reflow Editor; Building your Playlist; Using
  Groups and Arrangements; Planning Center Online Preferences; Using Planning Center; Adding a
  Planning Center Plan; Network Link; TCP/IP Connections with ProPresenter API; Using Scrolling Text;
  Using Advanced Text Fill Options; Using Background Effects; Using Playback Markers; Using Timelines;
  How to Add Text Animations; How to Add Stickers; Using the Calendar; What Is A Smart Playlist;
  Playlist Templates; Using Slide Destination; Audio Routing; Audio Outputs; Setting Up A Video
  Input; Setting Up An Audio Input; Alpha Keying; Windowed Output; Multiviewer Output; Edge Blending;
  Using HDR; Recording; Streaming to RTMP; Quick Search; Maintaining Text Attributes; Display
  Copyright Information; Warning Signs; Communication Devices; MIDI Setup; DMX; Seat Types;
  Languages; House of Worship toggle; Test Patterns; Media Management; Search Paths; ProContent;
  ProPresenter Control; Remote App Interface; Multiple Bible Versions; Timecode; Video and Audio
  Stream Actions; AirCast Receiver; How to Disable Screens.
- Release notes page: renewedvision.com/propresenter/release-notes (v17 → 22.2 beta).
- Feature list: renewedvision.com/propresenter/all-features.
- Protobuf schema: `proto/*.proto` (ProPresenter 7 proto, MIT, greyshirtguy).
- Fixtures: `tests/fixtures/pro7/*.pro`, `tests/fixtures/pro6/*.pro6`.
