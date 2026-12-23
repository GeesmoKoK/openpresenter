# Audit round 21: OpenPresenter vs ProPresenter

Runs: copy of the program, offscreen, fresh demo workspace, JavaScript through `--eval`, screenshots.
The functions behind menus and controls were called; no clicks or keys were sent.
Areas: same song name in several libraries, deleting and renaming what is live or listed, slide notes, stage message,
moving playlists, message timers.

## F1 (functional, high). Deleting a song or a library, or renaming a library, makes a playlist item play another song of the same name
**ProPresenter.** One playlist can hold presentations from any library (Renewed Vision support article 360041344234,
search extract only). No source on what happens to the item when its presentation or library goes away. Showing another
document without saying so is wrong in any case.
**OpenPresenter.** When the stored location of an item is gone, `pro::resolveUrl` searches by file name alone
(`src/core/prodoc.cpp:247-255`), the current library first (`src/app/appcontroller.cpp:345`). That fallback is meant for
documents from another computer. `renameLibrary` and `deleteLibrary` leave the playlists as they are
(`src/app/importers.cpp:1761-1778`), and so does `deletePresentation` (`src/app/appcontroller.cpp:238-245`).
**Reproduce.** Two libraries, Default and Youth, each with its own "Amazing Grace". Playlist "Sunday" holds the Youth one.
- Delete the Youth song: the item is now `Default/Amazing Grace.pro`, `missing = false`.
- Or delete the library Youth: same result; triggering the item puts "Amazing grace how sweet the sound..." on screen
  instead of the Youth words.
- Or rename Youth to "Students": the item again resolves to the Default song and triggering it sends that one.
  Renaming the library back brings the Youth song back.

**Why it matters.** A service list built last week can put the wrong lyrics or the wrong arrangement on screen, with no
missing mark and no notification. Seen in one run, not investigated: after the library was deleted the slide view still
showed the old Youth thumbnail while the output showed the Default words.
**Fix.** Renaming a library rewrites the item paths, as renaming a presentation does. The name search must not pick a
document from another library than the one the item names; show the item as missing instead.
**Test.** After each of the three steps the item is either the Youth song (rename) or `missing` (delete).
**Confidence: high** (run).

## F2 (functional, medium). Slide notes being typed are lost when another presentation is clicked
**ProPresenter.** No source needed: lost work.
**OpenPresenter.** The notes field saves only on `onEditingFinished`, and its text is bound to the current slide's notes
(`src/qml/EditorView.qml:387-388`). A click on a library or playlist item sets the selection without taking the focus
first (`src/qml/LibraryPanel.qml:367-369`), so the binding overwrites the typed text before it is saved.
**Reproduce.** Edit mode, Amazing Grace slide 1, focus "Slide notes", type `Band: capo 2`, then select It Is Well
(`App.selectedPath`, what the click does). The field is empty, and slide 1 of both songs has no notes. Control: moving the
focus away before selecting saves the note in Amazing Grace.
**Why it matters.** Notes for the speaker or band disappear with no message. Round 9 repaired the same loss on Quit only.
**Fix.** Call `leaveField()` before the selection changes, or commit the notes for the slide they were typed on when the
editor's path or cue changes.
**Test.** After the steps above, slide 1 of Amazing Grace has the note.
**Confidence: high** for the call (run); not verified with a real mouse click.

## F3 (functional, medium). Playlists and playlist folders cannot be put in another order
**ProPresenter.** The ProPresenter 6 guide describes dragging playlists and folders
(learn.renewedvision.com/propresenter6/introduction-to-propresenter/playlists, search extract only). No ProPresenter 7
source checked for the exact gesture.
**OpenPresenter.** Dropping a playlist on another playlist does nothing (a playlist row accepts only documents,
`src/qml/LibraryPanel.qml:231-239`); the context menu has only "Move to" a folder or Top Level (`:478-481`), and
`movePlaylist` always appends (`src/app/importers.cpp:1819-1835`).
**Reproduce.** Create "Morning", "Evening" and a folder "Folder". Order: Morning, Evening, Folder. The only way to move
one is to the end: "Move to > Top Level" on Morning gives Evening, Folder, Morning. The drag part is read, not run.
**Why it matters.** Weekly playlists stay in the order they were created; a new one cannot be put at the top.
**Fix.** Drop between rows reorders, as playlist items already do; `movePlaylist` takes a position.
**Test.** Moving Evening before Morning gives Evening, Morning, Folder, and survives a restart.
**Confidence: high** (run for the menu, read for the drag).

## U1 (behaviour, medium). On a fresh installation the stage message shows on no screen
**ProPresenter.** A layout shows the stage message only if it has the message object (Renewed Vision stage screen
material, search extract only), so that part matches. No source on whether its default layout has one.
**OpenPresenter.** The layout used by default is the first preset, Current/Next, which has no message object
(`src/app/stage.cpp:292-295`, `:350`). Only "Current/Next + Clock" and "Countdown + Message" have one. The Stage panel
accepts the message, the button turns to "Hide", and nothing says that no screen shows it.
**Reproduce.** Fresh workspace, a slide live, stage message `NURSERY: parent of child 42 please come`, Show. The stage
window shows current and next lyrics only.
**Why it matters.** An urgent call to the platform is believed sent and is not.
**Fix.** Add the message object to Current/Next, or say in the panel that no active stage layout shows the message.
**Test.** With default settings the message is in the picture of the stage window.
**Confidence: high** (run, seen); medium on which fix.

## Covered without a finding to report
- Deleting the live presentation: the slide stays on screen, Next and Previous do nothing.
- Removing a timer used by a shown message leaves the message without the time; not counted.
- Not covered: builds during a show, media in/out and end behaviours, auto-advance loops, windowed output reopening,
  cut and paste between songs, workspace import.

## Repairs
- F1: a playlist item whose song is gone is marked as missing; only items from another computer are looked for by name, first in the library they
  name. Renaming a library takes the items of playlists and templates along. Test: `playlistItemsKeepTheirSong` (rename and a missing file; the
  deletion of a whole library was not run).
- F2: a field of the editor is saved for its own slide before another slide or song is shown. Test: `notesStayWhenAnotherSongIsChosen`.
- F3: a playlist or folder dropped on the upper or lower part of a row goes before or after it; on the middle of a folder, into it.
  Test: `playlistsCanBeSorted` (the function; the drag itself was not run).
- U1: the Stage panel says so when no stage screen has a place for the message (seen in a picture, no test). The default layout is unchanged.
