# Ambón — Functional & UI Specification

Target parity: **ProPresenter 22.x** (Renewed Vision). Latest builds at time of writing:
22 (Nov 5 2026), 22.0.1 (Nov 12), 22.1 (Dec 1), 22.2 beta (Dec 17 2026).
Spec date: 2026-12-20.

Ambón is an original Qt 6 / QML application. It must match ProPresenter's workflow, layout,
behaviour, shortcuts and file formats. It must NOT use the ProPresenter name, logo, icon artwork,
the Renewed Vision brand, or any bundled ProContent / Bright Side theme assets. Every icon is drawn
from scratch (we describe the glyph so our icon set can mimic the meaning, not the pixels).

## 0. How to read this document

### 0.1 Confidence tags

Every non-obvious statement carries one of these tags:

| Tag | Meaning |
|-----|---------|
| **[KB]** | Stated in an official Renewed Vision support article (support.renewedvision.com, 242 articles pulled 2026-12-20). |
| **[RN]** | Stated in the official release notes (renewedvision.com/propresenter/release-notes). |
| **[PROTO]** | Derived from the ProPresenter 7 protobuf schema in `ambon/proto/` (greyshirtguy, MIT). These are the field names/enums the real app serialises, so they are authoritative for options that exist. |
| **[FIX]** | Verified by decoding our own fixtures in `ambon/tests/fixtures/pro7/*.pro` with `protoc --decode=rv.data.Presentation`. |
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
+-------------------+                                                  |  [X] ♪ 💬 ▤ 📣 T ▣ 🎥 |
| PLAYLIST /        |                                                  +---------------------+
| DETAIL VIEW       |                                                  | TRANSPORT           |
| (items of the     +--------------------------------------------------+---------------------+
|  selected         | SLIDE VIEW FOOTER (30 px): +  ◆slide transition  | SHOW CONTROLS       |
|  library or       |  (◆media transition)      [▦][≡][T] (…) ——o——    | tabs: ♪ ▭ ⏱ 💬 ▤ [M] |
|  playlist)        +--------------------------------------------------+                     |
|                   | MEDIA BIN (optional, ~300 px tall, spans left+   |  (Audio bin /       |
|                   |  centre columns): outline | content grid         |   Stage / Timers /  |
|                   |  footer: + ◆media transition [filter] [▦][≡] —o— |   Messages / Props /|
+-------------------+--------------------------------------------------+   Macros content)   |
                                                                       +---------------------+
```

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
| 5 | **ProContent** | Toggles ProContent inside the Media Bin (opens bin if closed; navigates to ProContent if bin shows a playlist; closes bin if ProContent already shown) [KB]. Ambón: generic "Content Store" slot, P2. |
| 6 | **Media** | Show/hide Media Bin. ⌃V (mac) / Ctrl+Shift+V (win) [KB]. |
| 7 | **Looks** | Popover: list of Look presets, current one checked, click = make live; "Edit Looks…" [KB/INF]. |
| 8 | **Live** | Start/stop capture (record/stream); opens Capture Settings. Indicator colours: green ok, yellow dropping frames, red lost/stopped [KB]. |
| 9 | **Audience** / **Stage** toggles | Turn system-display audience / stage screens on/off. Status dot above (green = on). SDI, NDI, Syphon outputs are always on and unaffected [KB]. ⌘1 / ⌘2. |
| 10 | **Notifications** (bell) | Feed of account notifications & product updates [KB]. |
| 11 | **Status** | Active account (click → Account settings), active workspace + workspace switcher, Cloud sync progress, Media Manager pause/restart [KB]. |

The legacy "Store" button is hidden with HoW integrations off [KB]; not needed in Ambón.

### 1.3 Library & Playlist sidebar (left)

**Outline view (top)** [KB/INF]:
- Header row: "Library" label, "+" button. "+" menu [KB/INF]: New Presentation…, New Library,
  New Playlist, New Playlist Folder, New Playlist from Template, Planning Center Service (HoW),
  Import… .
- Section "Libraries": each library row (book/folder glyph + name). Selected row highlight.
- Section "Playlists": tree of playlists and playlist folders (disclosure triangles). Planning
  Center playlists use a blue Planning-Center-style badge [KB]; Ambón: blue "calendar-check" glyph.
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
  Presentation/Announcements [KB/INF], Export… .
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
- Media-only cues (media dragged between slides) render as media thumbnails without text [KB].

**Slide view footer** (left → right) [KB/INF]: "+" (new slide / add cue menu), global **slide
transition** button (orange icon + name/duration), global **media transition** button (purple icon;
only here when Media Bin is closed) [KB], spacer, view-mode buttons, "…", size slider.

**Slide context menu** (right-click) [KB/INF]:
Edit Slide; Cut / Copy / Paste / Duplicate / Delete; Group ▸ (existing groups, Other…, New Group);
Label ▸ (labels list, Edit Labels…); Add Action ▸ (see §4.17 list) [KB]; Edit Action ▸ / Remove
Action(s) ▸ [KB]; Theme ▸ (apply theme slide to selection) [KB]; Transition… (slide-level) [KB];
Go to Next Timer… [KB]; Hot Key ▸ [INF]; Enable / Disable Slide [KB]; Copy Text / Quick Edit
(right-click typo fix) [KB "Quick Edit"]; Inspector (for media cues) [KB].

Drag & drop onto the slide view: media file / media cue → creates a media action on the slide (drop
on slide) or a standalone media cue (drop between slides) [KB]; macro, prop, timer, message, look,
stage layout, audio, media playlist, audio playlist → adds that action [KB].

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
     Ambón: do NOT implement Clear to Logo (match v22).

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
- **Footer**: "+" (New Playlist, New Playlist Folder, New Smart Playlist, Import Media… [KB]);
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

### 2.1 Application menu ("Ambón" on macOS)

| Item | Shortcut |
|------|----------|
| About Ambón | — |
| Check for Updates… | — |
| Settings… | ⌘, / Ctrl+, [KB] |
| Key Mappings… (Windows: Edit ▸ Key Mappings) | — [KB] |
| Services ▸ (macOS) | — |
| Hide Ambón | ⌘H / n/a [KB] |
| Hide Others | ⌥⌘H / n/a [KB] |
| Show All | — |
| Quit Ambón | ⌘Q / Ctrl+Q [KB] |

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
| ProPresenter Control (local web remote) → Ambón "Web Control" | — [KB] |
| Download Manager | n/a / Ctrl+J [KB] |
| Slide View ▸ Grid / Table / Easy, Slides by Group (v21.3) | — [RN] |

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
| Enable Calendar (toggle) | has a shortcut [KB, key unspecified] → Ambón ⌘⇧E [EST] |
| New Event | has a shortcut [KB] → Ambón ⌘⇧N in calendar context [EST] |

### 2.9 Window

| Item | Shortcut |
|------|----------|
| Minimize | ⌘M / n/a [KB] |
| Zoom | — |
| Find My Mouse | ⌥M / Alt+M [KB] (draws a pulse around the cursor on all screens) |
| New Windowed Output ▸ <screen> | — [KB] |
| Bring All to Front | — |

### 2.10 Help

ProPresenter Help (→ Ambón docs), Keyboard Shortcuts, Release Notes, Report an Issue… [KB "Help ▸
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
   Media layer above background with its own end behaviour [PROTO LayerType]).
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
looping media object (Shape ▸ Fill ▸ Inspector for effects/colour). Ambón: P2, generic animated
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
(Bible-specific transition, does not follow global) [KB].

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
Bibles are licensed downloads (account) [KB]; Ambón: import open formats (OSIS, Zefania XML,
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
5. **Audio**: master volume, per-channel volume/mute, routing matrix (media channels × Ambón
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
- "Default" (top-left) reverts the context to the global transition [KB].
- Global slide transition and global media transition buttons offer Cut, Dissolve (0.1–5.0 s), and
  "Advanced…" [KB].
- Ambón transition set (P1 minimum): Cut, Dissolve, Fade Through Color, Push (4 dir), Wipe (8 dir),
  Slide/Move In (4), Reveal (4), Zoom In/Out, Iris/Circle, Blur Dissolve, Flip (3D), Cube (3D),
  Page Curl, Swap, Doorway, Ripple, Mosaic, Light Leak [INF — exact PP list unpublished].
- Hierarchy (most specific wins): object build > slide transition > presentation transition >
  global slide transition. Media: cue transition > global media transition. Props, Bibles and
  Messages have their own transition buttons and do NOT follow global [KB].
- Looks have their own cross-dissolve duration (§4.3) [KB].
- With Cut slide transition, text animations of outgoing and incoming slides overlap; with Dissolve
  the outgoing slide dissolves quickly while the incoming animates [KB].

