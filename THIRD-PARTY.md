# Third-party software

| Component | Licence | Use |
|---|---|---|
| [Qt 6](https://www.qt.io) | LGPL-3.0 (some modules GPL-3.0) | Program framework, shipped as separate shared libraries that you may replace. Source: https://download.qt.io |
| [FFmpeg](https://ffmpeg.org) | LGPL-2.1 | Media playback, shipped with Qt Multimedia as shared libraries |
| [Protocol Buffers](https://protobuf.dev) | BSD-3-Clause | Document format |
| [Loro](https://github.com/loro-dev/loro) | MIT | Reads ProPresenter 22 documents (`third_party/lorojson`), linked in with about 100 smaller Rust crates, all listed in its `Cargo.lock`: MIT, Apache-2.0, BSD, BSL-1.0, Zlib, Unlicense, Unicode-3.0, and [imbl](https://github.com/jneem/imbl) (MPL-2.0+, unmodified; source on https://crates.io) |
| [SQLite](https://sqlite.org) | Public domain | Reads ProPresenter 22 databases, through Qt SQL |
| [Presenter Garage](https://github.com/eugenius1/presenter-garage) | GPL-3.0 | Its notes and code on the ProPresenter 22 workspace format, on which `src/app/pp22.cpp` is based |
| [python-propresenter](https://github.com/featherbear/python-propresenter) | MIT | Its code showed the format of ProPresenter 6 playlists; none of it is included |
| [zlib](https://zlib.net) | zlib | Bundles |
| [OpenSSL 3](https://www.openssl.org) | Apache-2.0 | HTTPS (Linux packages) |
| [Hanken Grotesk](https://github.com/marcologous/hanken-grotesk) | OFL-1.1 (`src/fonts/OFL.txt`) | Typeface of the interface |
| libxcb, libxkbcommon | MIT | Window system (Linux packages) |
| [ProPresenter7-Proto](https://github.com/greyshirtguy/ProPresenter7-Proto) | MIT | Schemas in `proto/` (`proto/LICENSE.ProPresenter7-Proto`) |
| [Pro7ChordEditor](https://github.com/greyshirtguy/Pro7ChordEditor), [ProPresenter-Parser](https://github.com/ChrisMBarr/ProPresenter-Parser) | MIT | Sample documents in `tests/fixtures` (licences there) |
