> **Note (rename).** The app has since been renamed **OpenPresenter** (executable `openpresenter`, `OPENPRESENTER_ROOT`).
> This report is kept as written at the time, so it still says Ambón, `build/ambon` and `AMBON_ROOT`.

# Audit round 01: Ambón vs ProPresenter

Date: 2026-12-22. Binary: `build/ambon` as it was, not rebuilt. Fixtures: `tests/fixtures/pro7/*.pro`.
Screenshots are in `/tmp/claude-1000/s/368714180874/scratchpad/audit1/`. Run it with:
`AMBON_ROOT=<root> XDG_CONFIG_HOME=<cfg> QT_LOGGING_RULES="qml.debug=true" build/ambon --open ... --screenshot ...`.
Without `qml.debug=true` this machine hides `console.log` from `--eval`.
Keys and clicks were sent from `--eval` with a QtTest `TestCase` (see "How to reproduce" in each finding).

| id | title | kind | confidence |
|----|-------|------|------------|
| F1 | Up/Down arrows change slides; in ProPresenter they move between playlist/library items | functional | medium-high |
| F2 | Slide right-click ▸ Group lists only this presentation's groups, not the global Groups list (Chorus, Bridge…); no "Other…" | functional | high |
| F3 | The toolbar **Text** button does nothing (no quick-format popover for the selected slides) | functional | high |
| U1 | Table view has no group label rows and no slide number/name | UI | high |
| U2 | The slide view "…" options are almost all missing (Slides by Group, background colours, Table/Easy text options, Truncate) | UI | high |
| U3 | The Looks toolbar icon is an eye; ProPresenter's is a moustache/glasses (disguise) glyph | UI | medium |


---

## F1. Up/Down arrows change slides; in ProPresenter they move between playlist/library items

**ProPresenter.** Renewed Vision's own "Volunteer Operator's Guide to ProPresenter 7" (official blog,
https://renewedvision.com/blog/volunteer-operators-guide-to-propresenter-7): "the right arrow to go to the next
slide, the left arrow to go to the previous slide", "the space bar to go to the next slide", and "the up and down
arrows to switch between different items in your playlist or library". The official shortcut table
(https://support.renewedvision.com/hc/en-us/articles/360042123293-Keyboard-Shortcuts-in-ProPresenter) lists only
Right/Left for Next/Previous Slide and has no Up/Down row as slide navigation.

**Ambón.** `src/qml/Main.qml:141-142` binds `["Space", "Down", "PgDown"]` to `App.next()` and `["Up", "PgUp"]` to
`App.previous()`. To reproduce: open Amazing Grace, trigger row 0, send Down, Down, Up through a QtTest TestCase.
The log shows `before 0`, `after Down 1`, `after 2xDown 2`, `after Up 1`, so the live slide moves.
Screenshot: `f_updown.png`. No command moves the item selection in the library or playlist: grep for "next item" finds nothing.

**SPEC.md is wrong here.** §5.1 (line 1442-1443) lists ↓ as Next slide and ↑ as Previous slide, tagged [INF].
That conflicts with the official guide.

**Expected fix.** In Show mode with focus outside text fields, Down/Up should select the next/previous item of the
selected playlist, or the next/previous presentation of the library list when a library is selected. The slide grid
then shows that item. It must not trigger anything: Right/Space then goes to its first slide. Keep Space and
PgDown/PgUp for slides, because clickers send them. Files: `src/qml/Main.qml` (shortcuts), `src/app/appcontroller.cpp`
(selected item step, next to `setSelectedItem`), `src/qml/LibraryPanel.qml` (keep the highlighted row in view),
and SPEC §5.1.

**Confidence: medium-high.** The source is official (renewedvision.com) but it is a tutorial transcript, not the
shortcut table. Up/Down item navigation is long-standing ProPresenter behaviour.

---

## F2. Slide right-click ▸ Group offers only this presentation's groups, not the global Groups list

**ProPresenter.** KB "Using Groups and Arrangements for Presentation Organization"
(https://support.renewedvision.com/hc/en-us/articles/360041809973): right-click the first slide, "select "Group"
and then choose either an existing Group Label or choose Other to enter your own". The existing group labels come
from the Groups list kept in Settings. The official preferences page says you "add new Groups and Labels and set
their color" there, and that groups carry hot keys (learn.renewedvision.com/propresenter/preferences, through
search; the host did not resolve for a direct fetch). The PP6-era KB article
https://support.renewedvision.com/hc/en-us/articles/360011515094 says the same: a new label made with "Other" is
saved for later use, and a group's hot key is set on its first slide. In practice this is how an operator marks a
new song's slides as Chorus, Bridge and so on.

**Ambón.** The Group submenu (`src/qml/SlideGrid.qml:235-243`) is built from `slides.groups`.
`SlidesModel::groups()` (`src/app/slidesmodel.cpp:113-121`) returns only `doc->cue_groups()`, the groups already in
this file, plus "New Group…" (a name-only dialog, no colour). The global list `Prefs.groups()`
(`src/app/settings.cpp:55-70`) is never offered. Its defaults are Verse 1-4, Pre-Chorus, Chorus, Bridge, Tag,
Intro, Outro, Ending, Blank. The menu was dumped from the running app with `--eval`:
- Amazing Grace: `Group ▸ Verse 1 | Verse 2 | Verse 3 | Ending | — | New Group…`
- Blank Slides: `Group ▸ Intro | Verse 1 | Ending | — | New Group…`
- `Prefs.groups`: Verse 1, Verse 2, Verse 3, Verse 4, Pre-Chorus, Chorus, Bridge, Tag, Intro, Outro, Ending, Blank

So you cannot mark a slide of Amazing Grace as "Chorus" without typing it again. A group made that way has no
colour and no hot key, and the item is called "New Group…" instead of "Other…".
Screenshot: `ctx.png` (context menu). The submenu content is from the log, because the Group submenu does not
open from simulated hover.

**Expected fix.** Group ▸ should list the global Groups (Settings ▸ Groups) in their order and colours, then the
presentation's own groups that are not in that list, then "Other…". Choosing a global group adds a `cue_group`
with that group's UUID, name, colour and hot key, or reuses it if the file already has it. A group typed through
Other… should also be added to the global list, like PP6/7 does. Files: `src/qml/SlideGrid.qml` (menu),
`src/app/slidesmodel.cpp`, `src/app/slideops.cpp` (`setGroup`/`newGroup`, which take name, colour and hot key from
Prefs), `src/app/settings.cpp`.

**Confidence: high.** The KB text says "existing Group Label … or Other". The global groups list exists in
ProPresenter's settings and in Ambón's own Prefs, but Ambón never offers it in the menu.

---

## F3. The toolbar Text button does nothing

**ProPresenter.** KB "Understanding the ProPresenter User Interface"
(https://support.renewedvision.com/hc/en-us/articles/360041345954): the Text button lets you format the text of
your selected slides: font, alignment, stroke and shadow. The Learn page (through search) says it applies the
formatting "to the currently selected slide(s) or Presentation(s)". SPEC §1.2 #2 says the same.

**Ambón.** `src/qml/TopToolbar.qml:29`:
`ToolButtonPP { text: qsTr("Text"); iconName: "text"; showLabel: !bar.compact }`. There is no `onClicked`, no
popover and no menu. No TextPopover exists anywhere in `src/qml`. In the running app, emitting `clicked()` on the
button leaves the window unchanged (`u_text_click.png`). The same test on the Theme button opens the Themes
popover (`theme_click.png`). The button draws hover and pressed states, so it looks working. GAPS.md does not list it.

**Expected fix.** Clicking Text opens a popover anchored under the button, like ThemePopover. It holds font family,
style, size, colour, alignment (left/centre/right/justify), stroke (on/off, colour, width) and shadow (on/off,
colour, blur, offset). The values apply to every text element of the selected slides, or to the whole selected
presentation when no slide is selected, with one undo step. Reuse the text code of the editor inspector
(`EditorInspector.qml`, `src/app/editorops.cpp`). Files: `src/qml/TopToolbar.qml`, a new `src/qml/TextPopover.qml`,
`src/app/editorops.cpp` or `slideops.cpp`.

**Confidence: high.** It is plainly visible in the code and in the app, and the official description is explicit.

---

## U1. Table view has no group label rows and no slide number/name

**ProPresenter.** KB "Slide View Options in ProPresenter"
(https://support.renewedvision.com/hc/en-us/articles/360041344174): Table View shows "your slides in an outline
type model". "The Group Label appears at the top of each Group and the Group color extends down the left-most
side of the Slide View Area". It also shows Slide Notes.

**Ambón.** In Table view (`src/qml/SlideGrid.qml:162-189`), each row has a 6 px group colour strip, a thumbnail,
the text and the notes. Nothing shows the group name: there is no header row per group and no section. The slide
number and label are not shown either, although the grid tile has them. Screenshot: `table.png` (v7 - Come Thou
Fount, groups Blank/v1/v2/v3). The red and blue strips are visible, but the operator cannot read which group is
which.

**Expected fix.** Use a ListView `section` keyed on the group: a header row with the group name, filled with the
group colour or with a colour chip, about 22 px high, bold 11-12 px. Keep the colour strip running down the whole
group on the far left. The row should also show the slide number, and the slide label when set. Files:
`src/qml/SlideGrid.qml` (table delegate), maybe a group role in `src/app/slidesmodel.cpp` (it already has
`group`).

**Confidence: high.** The KB quote is explicit and the screenshot shows the missing header.

---

## U2. The slide view "…" options are almost all missing

**ProPresenter.** Same KB (https://support.renewedvision.com/hc/en-us/articles/360041344174):
- The three-dot menu holds "Slides by Group" (rows per group), "Thumbnail Background Color" and "Table Background
  Color" (it "changes the background of the table itself").
- It holds text options to "set the font, size, color, style, and alignment of the text".
- It holds "Truncate" (beginning, middle or end).
- Easy View uses the same text options, applied to the thumbnail, and can toggle Media Actions.

SPEC §1.5 (line 180-186) lists all of these, and says v21.3 also put them in the View menu with key-mappable
commands [RN].

**Ambón.** The "…" menu (`src/qml/SlideGrid.qml:289-296`) has only "Show Action Icons" and "Easy View Text Size ▸
12/15/18/24/32". Dumped from the running app: `view options menu: Show Action Icons | Easy View Text Size`. Grep
for "Slides by Group", "Truncate", "Table Background" and "Thumbnail Background" finds nothing in `src/`, and the
View menu has none of them. Screenshot: `u_table_viewmenu.png`.

**Expected fix.** Make the "…" content depend on the view:
- Grid: Slides by Group, Thumbnail Background Color.
- Table: Slides by Group, Thumbnail Background Color, Table Background Color, Font, Size, Color, Style, Alignment,
  Truncate (Beginning/Middle/End).
- Easy: the same text options, applied to the thumbnail text, plus Show Media Actions.

Save the values in Prefs and also put them in the View menu as key-mappable commands. "Slides by Group" in Grid
starts a new row at each group. Files: `src/qml/SlideGrid.qml`, `src/qml/SlideTile.qml`, `src/qml/MainMenu.qml`
(View), `src/app/keymap.cpp`.

**Confidence: high.** Official KB, and the menu was dumped from the app.

---

## U3. The Looks toolbar icon is an eye instead of the moustache/glasses (disguise) glyph

**ProPresenter.** KB "Understanding the ProPresenter User Interface"
(https://support.renewedvision.com/hc/en-us/articles/360041345954): "This Moustache/Glasses icon allows you to
quickly choose your active look."

**Ambón.** `src/qml/TopToolbar.qml:73` uses `iconName: "looks"`, and `src/qml/Icon.qml:27` draws it as an eye (an
almond outline with a pupil). Ambón also uses an eye for object visibility in the editor's Objects list
(`edit.png`), so the same glyph means two things. A ProPresenter user looks for the disguise glyph. Screenshots:
`show.png` and the toolbar of any other shot.

**Expected fix.** Draw an original "disguise" glyph for `looks` in `Icon.qml`: round glasses over a moustache, in a
single-stroke line style like the other icons, drawn from scratch and not traced from the vendor. Keep the eye for
visibility toggles. SPEC §1.2 #7 should describe the glyph.

**Confidence: medium.** The KB quote is explicit, but this is a cosmetic difference about icon meaning.

---

## Side notes (not counted)
- Slide context menu: "Actions & Go to Next Timer…" draws as "Actions _Go to Next Timer…". Qt Quick reads the `&`
  as a mnemonic (`SlideGrid.qml:272`, visible in `ctx.png`). Use `&&`, or split it into the ProPresenter items
  "Add Action ▸" and "Go to Next Timer…" (SPEC §1.5).
- Context menu rows are about 40 px high (Qt Quick Basic style), so the slide menu is about 650 px tall.
  ProPresenter uses native, compact menus.
- The header shows the internal name "v7-Come-Thou-Fount", but the library list shows the file name "v7 - Come Thou
  Fount" (`fount.png`). Not confirmed against ProPresenter.
