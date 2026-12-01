# Credits and Licenses

This project is a fork; most of the engine below was written by other people and is used under the GPL.
Thank you to all of them.

## Engine

| Project | Role | License |
|---|---|---|
| [reone](https://github.com/modawan/reone) | the Odyssey engine reimplementation this repository forks — resource formats, scripting, scene and gameplay systems | GPL-3.0 |
| [seedhartha/reone](https://github.com/seedhartha/reone) | the original reone project, before the current maintainership | GPL-3.0 |

Fork-specific work (64-bit Windows build, HDR rendering pipeline, settings panel, Outfitter, mod manager,
benchmark suite, patcher, and release tooling) is maintained in this repository.

## Bundled libraries

These live in the tree or ship in the release archive and keep their own terms:

| Library | Use | License | Text |
|---|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) | settings panel, console UI | MIT | `extern/dearimgui/LICENSE.txt` |
| [glad](https://github.com/Dav1dde/glad) | OpenGL loading | `(WTFPL OR CC0-1.0) AND Apache-2.0` | License texts included in the release |
| [GLM](https://github.com/g-truc/glm) | vector and matrix math | MIT | `extern/glm/copying.txt` |
| [libbacktrace](https://github.com/ianlancetaylor/libbacktrace) | symbolized crash reports (non-MSVC builds) | BSD-3-Clause | `extern/libbacktrace/LICENSE` |
| [cmudict](https://github.com/cmusphinx/cmudict) | pronunciation dictionary for speech | BSD-2-Clause | `extern/cmudict/LICENSE.txt` |
| [stb](https://github.com/nothings/stb) | image helpers | MIT / public domain | upstream |
| [SDL3](https://github.com/libsdl-org/SDL) | window, input, GPU surface | zlib | via vcpkg |
| [OpenAL Soft](https://github.com/kcat/openal-soft) | audio output | LGPL | via vcpkg |
| [FFmpeg](https://ffmpeg.org/) | movie decode | LGPL for this build | via vcpkg |
| [Boost](https://www.boost.org/) | program options, JSON, stacktrace | BSL-1.0 | via vcpkg |
| [fmt](https://github.com/fmtlib/fmt) | text formatting | MIT | via vcpkg |
| [libmad](https://www.underbit.com/products/mad/) | MP3 decode | GPL-2.0-or-later | via vcpkg |

## Assets and trademarks

No game data is redistributed. *Star Wars*, *Knights of the Old Republic* and related marks belong to their
owners; this is an unofficial fan project.

The release archive includes the vcpkg license notices for its configured triplet, plus the bundled local
license texts and extracted notices for stb and Khronos. Dependencies retain their own licenses; see
`THIRD_PARTY_LICENSES.txt` in the archive.

## Licensing of this repository

The engine and fork-specific code are licensed under GPL-3.0; see [`COPYING`](COPYING). Sources ship with every
release, as the GPL requires. Third-party components retain their own terms.
