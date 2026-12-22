# OpenPresenter

A free presentation program for churches and live events: lyrics, Bible verses, media, timers, messages and
stage screens. It opens and writes ProPresenter 7 documents (`.pro`) and works in a similar way.
It is an independent program, not made or approved by the makers of ProPresenter.

Written in C++20 with Qt 6 (QML) and Protocol Buffers.

## Build

You need CMake 3.21+, a C++20 compiler, Ninja, Qt 6.8 or newer (with Qt Multimedia and Qt Shader Tools),
Protocol Buffers (library and `protoc`) and zlib.

**Only the Linux build is tested (Fedora 43, Qt 6.10).** The macOS and Windows steps should work, because the
code uses only portable Qt, but nobody has run them yet. MIDI output works only on Linux.

### Linux

Fedora:

```sh
sudo dnf install cmake ninja-build gcc-c++ protobuf-devel protobuf-compiler zlib-devel \
  qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtmultimedia-devel qt6-qtshadertools-devel
```

Debian / Ubuntu (a release that has Qt 6.8 or newer):

```sh
sudo apt install cmake ninja-build g++ libprotobuf-dev protobuf-compiler zlib1g-dev \
  qt6-base-dev qt6-declarative-dev qt6-multimedia-dev qt6-shadertools-dev \
  qml6-module-qtquick-controls qml6-module-qtquick-dialogs qml6-module-qtquick-layouts qml6-module-qtmultimedia
```

Then:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/openpresenter
```

### macOS (not tested)

```sh
xcode-select --install
brew install cmake ninja qt protobuf
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
open build/openpresenter.app
```

### Windows (not tested)

1. Install Visual Studio 2022 with "Desktop development with C++".
2. Install Qt 6.8 or newer (MSVC 2022 64-bit) with the Qt online installer. Tick Qt Multimedia and Qt Shader Tools.
3. Install [vcpkg](https://vcpkg.io), then `vcpkg install protobuf:x64-windows zlib:x64-windows`.
4. In an "x64 Native Tools Command Prompt" (change the paths to yours):

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_PREFIX_PATH=C:\Qt\6.10.0\msvc2022_64 ^
  -DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake
cmake --build build
C:\Qt\6.10.0\msvc2022_64\bin\windeployqt --qmldir src\qml build\openpresenter.exe
build\openpresenter.exe
```

## Tests

```sh
ctest --test-dir build --output-on-failure
```

They need no screen, and use temporary folders for documents and settings. The `e2e` test drives the real
main window with clicks and keys.

## Your files

The workspace is `Documents/ProPresenter`. Choose another folder in Settings ▸ Library & Media, or set `OPENPRESENTER_ROOT`.
Files that you delete, or that Clean Up Media removes, go to the system trash.

### Renamed from Ambón

The program used to be called Ambón. On the first start, if OpenPresenter has no settings yet, it copies the old
`Ambon` settings and its configuration and data folders. The old ones are left as they were.
For one release the old names still work: the `AMBON_*` environment variables (such as `AMBON_ROOT`) when the
`OPENPRESENTER_*` one is not set, and the API header `X-Ambon-Request` next to `X-OpenPresenter-Request`.

## Web control and API

Off by default. Turn it on in Settings ▸ Network, then open `http://127.0.0.1:50001/`, or View ▸ Web Control.

- Without LAN access, only the computer that runs OpenPresenter can connect.
- LAN access works only when a password is set. After that every request needs it (HTTP Basic, any user name).
- The connection is not encrypted. Use LAN access only on a network you trust.
- Answers contain names, states and the text of the live and next slides, never file paths or whole documents.

Commands from scripts need the header `X-OpenPresenter-Request: 1` (or a password).

`{id}` is a uuid, a name (percent-encoded) or a position from 0. Commands answer `204`, everything else is JSON.
All of them are `GET` unless noted.

| Path | |
|---|---|
| `/version` | |
| `/v1/trigger/next`, `previous`, `media/next`, `media/previous`, `audio/next` | |
| `/v1/libraries`, `/v1/library/{id}` | lists |
| `/v1/library/{id}/{presentation}/trigger`, `…/{presentation}/{slide}/trigger` | |
| `/v1/presentation/active`, `focused`, `{uuid}`, `slide_index` | |
| `/v1/presentation/{active, focused or uuid}/{slide}/trigger` | |
| `/v1/playlists`, `/v1/playlist/{id}`, `/v1/playlist/{id}/trigger`, `/v1/playlist/{id}/{item}/trigger` | |
| `/v1/clear/layer/{layer}` | `slide` `media` `props` `messages` `announcements` `audio` `video_input` |
| `/v1/clear/groups`, `/v1/clear/group/{id}/trigger` | |
| `/v1/macros`, `/v1/macro/{id}/trigger` | |
| `/v1/props`, `/v1/prop/{id}/trigger`, `clear` | |
| `/v1/messages`, `/v1/message/{id}/trigger`, `clear` | `POST` a trigger with `[{"name": "Token", "text": {"text": "Value"}}]` to fill in tokens |
| `/v1/timers`, `/v1/timers/current`, `/v1/timers/{start, stop or reset}` | |
| `/v1/timer/{id}/{start, stop or reset}`, `/v1/timer/{id}/increment/{seconds}` | |
| `/v1/looks`, `/v1/look/current`, `/v1/look/{id}/trigger` | |
| `/v1/stage/message` | `GET`, `PUT` a JSON string, `DELETE` |
| `/v1/stage/layouts`, `screens`, `layout_map`, `/v1/stage/screen/{id}/layout/{id}` | |
| `/v1/status/slide`, `layers`, `screens` | |
| `/v1/status/audience_screens`, `stage_screens` | `GET`, `PUT` `true` or `false` |
| `/v1/transport/{presentation or audio}/play`, `pause`, `current`, `skip_backward/{s}`, `skip_forward/{s}`, `go_to_end` | |
| `/v1/transport/{presentation or audio}/time` | `GET`, `PUT` seconds |
| `/v1/find_my_mouse` | |

## Documentation

- `docs/SPEC.md`: how the program should behave
- `docs/GAPS.md`: what is done and what is missing
