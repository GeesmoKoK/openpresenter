<p align="center"><img src="src/icon.png" width="112" alt=""></p>
<h1 align="center">OpenPresenter</h1>
<p align="center">Free, open-source presentation software for churches and live events.<br>
Lyrics, Bible verses, media, timers, messages and stage screens, for Linux and Windows.</p>
<p align="center">
<a href="https://github.com/GeesmoKoK/openpresenter/releases/latest"><b>Download</b></a> ·
<a href="#what-it-does">What it does</a> ·
<a href="#build-from-source">Build</a> ·
<a href="docs/GAPS.md">What is missing</a></p>

![The main window in Show mode: library, slides, live preview and timers](docs/images/show.png)

OpenPresenter runs the screens of a service or an event. One operator window controls what the audience sees, what the
people on stage see, and the media, timers and messages that go with it.

It opens and writes **ProPresenter 7** documents (`.pro`), playlists and workspace files, and works in a similar way, so
a team that knows ProPresenter can find its way around with its own songs. Parts of a document that OpenPresenter does
not understand are kept as they are.

> **Early version.** It has a large automated test suite, but it has not been through many real services yet, and
> its files have not been checked in the original program. Keep a copy of your library, and rehearse with it before you
> rely on it. OpenPresenter is an independent project, not made, approved or supported by the makers of ProPresenter.

## What it does

- **Slides:** groups, arrangements, playlists, hot keys, slide number + Enter, continuous playlists, multi-selection
- **Editor:** text, shapes, media and live video; gradients, strokes, shadows, builds, themes, chords, undo
- **Quick text work:** Reflow for a whole song as plain text, and Quick Edit during the show
- **Check Playlist:** before the service, a list of missing files, text that runs off the screen and fonts that are not installed
- **Motion backgrounds:** drawn live by the graphics card, with no loop to notice: 19 kinds, from a real fluid simulation to dunes, water or window light, in any colours
- **Bible:** USFM, OSIS, Zefania and JSON translations, several side by side, search by passage or words
- **Media:** videos, images and audio with in and out points, speed, fades, effects and playback markers
- **Live control:** timers, messages, props, macros, clear groups, a calendar, and a timeline that replays a show
- **Screens:** several audience screens with their own looks and masks, edge blending, and an editor for stage layouts
- **Import:** ProPresenter 6 (also a whole library with its playlists) and 7, PowerPoint (`.pptx`), plain text, and bundles with their media. ProPresenter 22 workspaces
  (File ▸ Import), read only: made from public notes about the format and tested only with synthetic workspaces, never
  yet with a real one. Please report how it goes with yours
- **Remote control:** a web page and an HTTP API, [off by default](docs/API.md)
- **Capture:** record the output to disk

[docs/GAPS.md](docs/GAPS.md) lists what is missing: NDI and SDI, streaming, LTC/MTC timecode, and a few others.

![The editor: slides, canvas and inspector](docs/images/edit.png)

## Install

Get the files from the [latest release](https://github.com/GeesmoKoK/openpresenter/releases/latest). They include
everything the program needs, and are for 64-bit Intel and AMD computers.

| System | File | How |
|---|---|---|
| Windows 10 and 11 | `OpenPresenter-…-x64-setup.exe` | Run it. It is not signed, so Windows shows a warning: More info ▸ Run anyway |
| macOS 13 or newer, Apple silicon (test version) | `OpenPresenter-…-arm64.dmg` | Drag it to Applications. It is not signed by Apple: open it once, then System Settings ▸ Privacy & Security ▸ Open Anyway |
| Fedora, RHEL 10, openSUSE | `OpenPresenter-…-x86_64.rpm` | `sudo dnf install ./OpenPresenter-*.rpm` (openSUSE: `sudo zypper install --allow-unsigned-rpm ./OpenPresenter-*.rpm`) |
| Other Linux (Ubuntu 22.04, Debian 12, Mint, Arch… or newer) | `OpenPresenter-…-x86_64.AppImage` | Make it executable and run it. No installation |

`SHA256SUMS` in each release has the checksums.

The macOS package is built and tested automatically, but nobody has used it by hand yet. There is none for Intel Macs. On macOS the program tells you about a new version, and you install it yourself.

### Updates

When it opens, OpenPresenter asks GitHub whether there is a newer version and, if so, offers to download and install it.
Nothing is downloaded or installed until you accept, and the download is checked against the checksum that GitHub publishes.
Turn this off in **Settings ▸ General ▸ Automatically check for updates**.

### Privacy

No account, no crash reports, no analytics. The update check is the only connection to the internet that the program makes.

## Your files

The workspace is `Documents/ProPresenter`. Choose another folder in Settings ▸ Library & Media, or set `OPENPRESENTER_ROOT`.
Files that you delete, or that Clean Up Media removes, go to the system trash.

## Build from source

You need CMake 3.21+, a C++20 compiler, Ninja, Qt 6.9 or newer (with Qt Multimedia and Qt Shader Tools),
Protocol Buffers (library and `protoc`) and zlib. Add `-DOPENPRESENTER_BUNDLED_PROTOBUF=ON` to let CMake fetch and build
Protocol Buffers for you. With [Rust](https://rustup.rs) (`cargo` 1.88 or newer) and Qt SQL (SQLite) it can also import
ProPresenter 22 workspaces; without them that menu item only says so (`-DOPENPRESENTER_PP22=OFF` leaves it out on purpose).
The first build downloads the Rust crates listed in `third_party/lorojson/Cargo.lock`.

### Linux

Fedora:

```sh
sudo dnf install cmake ninja-build gcc-c++ protobuf-devel protobuf-compiler zlib-devel \
  qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtmultimedia-devel qt6-qtshadertools-devel cargo
```

Debian / Ubuntu (a release that has Qt 6.9 or newer):

```sh
sudo apt install cmake ninja-build g++ libprotobuf-dev protobuf-compiler zlib1g-dev \
  qt6-base-dev qt6-declarative-dev qt6-multimedia-dev qt6-shadertools-dev \
  qml6-module-qtquick-controls qml6-module-qtquick-dialogs qml6-module-qtquick-layouts qml6-module-qtmultimedia \
  cargo libqt6sql6-sqlite
```

Then:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/openpresenter
```

### macOS

```sh
xcode-select --install
brew install cmake ninja qt protobuf
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
open build/OpenPresenter.app
```

### Windows

Install Visual Studio 2022 with "Desktop development with C++", Qt 6.9 or newer (MSVC 2022 64-bit, with Qt Multimedia and
Qt Shader Tools) and [vcpkg](https://vcpkg.io). Then, in an "x64 Native Tools Command Prompt" (change the paths to yours):

```bat
vcpkg install zlib:x64-windows-static-md
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENPRESENTER_BUNDLED_PROTOBUF=ON -DOPENPRESENTER_DEPLOY=ON ^
  -DCMAKE_PREFIX_PATH=C:\Qt\6.10.1\msvc2022_64 -DVCPKG_TARGET_TRIPLET=x64-windows-static-md ^
  -DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake
cmake --build build
cmake --install build --prefix C:\OpenPresenter
C:\OpenPresenter\bin\openpresenter.exe
```

MIDI output works only on Linux for now. [The build workflow](.github/workflows/build.yml) is the exact recipe of the
release packages.

### Tests

```sh
ctest --test-dir build --output-on-failure
```

They need no screen, and use temporary folders for documents and settings. The `e2e` test drives the real main window
with clicks and keys. On Linux, `tests/wayland.sh build` runs it again inside a hidden Wayland session.

## How it is made

C++20 and Qt 6 (QML), with Protocol Buffers for the documents.

| Folder | |
|---|---|
| `src/core` | Documents, rich text and slide drawing |
| `src/app` | Library, playlists, media engine, screens, show controls, network |
| `src/qml` | The interface |
| `proto` | The document schemas |
| `tests` | Unit and end-to-end tests |
| `docs` | [How it should behave](docs/SPEC.md), [what is missing](docs/GAPS.md), [the API](docs/API.md), and audits that compare it with the original |

Most of the code was written with an AI assistant (Claude), directed and tested by the author.

## Contributing

Bug reports with steps to repeat them are the most useful help, above all from real services, from Windows, and from
documents that look different here than in ProPresenter. Remove private data from a document before you attach it, and do
not attach songs that you may not share. For code, add a test and run `ctest` before you open a pull request.

## Licence

[GPL-3.0-or-later](LICENSE). Third-party parts and their licences are in [THIRD-PARTY.md](THIRD-PARTY.md).
ProPresenter is a trademark of Renewed Vision, LLC, used here only to describe compatibility.
