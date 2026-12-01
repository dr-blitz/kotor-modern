# kotor-modern

![GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)
![Windows x64](https://img.shields.io/badge/platform-Windows%20x64-lightgrey)
![Steam and GOG](https://img.shields.io/badge/stores-Steam%20%7C%20GOG-1b2838)
![KOTOR 1 and 2](https://img.shields.io/badge/games-KOTOR%201%20%7C%202-6a5acd)

**A 64-bit Windows engine for *Star Wars: Knights of the Old Republic* and *KOTOR II: The Sith Lords*,
with modern HDR lighting, widescreen UI scaling, an in-game settings panel, a mod manager, and a patcher
for Steam and GOG installs.**

`kotor-modern` is a fork of [reone](https://github.com/modawan/reone) (an open-source reimplementation of the
Odyssey engine). Instead of patching or hooking the original 32-bit DirectX 8 executable, the patcher backs up
`swkotor.exe` / `swkotor2.exe` with SHA-256 checksums and drops this 64-bit OpenGL engine in its place. You can
restore your vanilla install at any time from the same menu.

> **You need your own copy of the game.** This repository contains no game data. You must own KOTOR and/or
> KOTOR 2 (Steam or GOG); the engine reads the assets from your install and never modifies them. *Star Wars* and
> *Knights of the Old Republic* are trademarks of their owners. This is an unofficial fan project, not affiliated
> with Lucasfilm, BioWare, Obsidian or the stores.

![Modern lighting in a Taris cantina](docs/media/hero.jpg)

## Showcase

Classic renderer (left) against the modern lighting profile (right), same viewpoint and frame, captured
with the [benchmark suite](docs/BENCHMARKS.md). For full-resolution before/after comparisons with a draggable
split, zoom, and keyboard navigation, open the
[interactive comparison viewer](https://dr-blitz.github.io/kotor-modern/compare/) (also available offline at
[`docs/compare/index.html`](docs/compare/index.html)).

| What to look at | Classic | Modern |
|---|---|---|
| **Sun shadows**: a ship's long, soft shadow across the paving | ![Classic sun shadows](docs/media/shadows-classic.jpg) | ![Modern soft sun shadows](docs/media/shadows-showcase.jpg) |
| **Lightsaber light**: the blade lights the corridor around it | ![Classic corridor lighting](docs/media/saber-classic.jpg) | ![Modern lightsaber spill](docs/media/saber-showcase.jpg) |
| **Skin and faces**: subsurface scattering under low sun | ![Classic face shading](docs/media/face-classic.jpg) | ![Modern subsurface face shading](docs/media/face-showcase.jpg) |
| **Surface relief**: parallax and detail on stone and metal | ![Classic flat surfaces](docs/media/relief-classic.jpg) | ![Modern surface relief](docs/media/relief-showcase.jpg) |
| **Bounce light**: neon and lamps color the cantina | ![Classic cantina lighting](docs/media/bounce-classic.jpg) | ![Modern colored bounce light](docs/media/bounce-showcase.jpg) |

## Features

**Rendering** (the modern lighting profile; classic rendering stays one switch away with `--lighting 0 --pbr 0`)

- HDR pipeline with ACES tone mapping and an exposure control; the levels' baked lighting is kept and tone mapped.
- Detail normals and parallax relief on level geometry; skin subsurface scattering on characters.
- Screen-space bounce light (SSGI), SSAO and screen-space reflections.
- Soft shadows with an adjustable penumbra, contact shadows and cascaded sun shadows.
- Bloom, FXAA and sharpening.
- Lightsabers and blaster bolts are real dynamic lights: a corridor brightens when a blade ignites.
- Per-pixel motion vectors are written every frame (used by the optional DLAA build, see below).

**Interface and display**

- Borderless, fullscreen or windowed at any resolution, switchable at run time.
- Interface aspect policy and HUD anchoring so the 4:3-authored UI stays usable on 16:9, 21:9 and wider screens.
- Frame limiter, vsync and field-of-view settings.
- `F1` or `Insert` opens the settings panel: Display, Graphics, Outfitter, Mods, Console, Cheats, Camera and
  Performance. Settings are saved to `reone.cfg`.

**Game features**

- **Mod manager:** mods live in their own folders and mount in a chosen order, without copying files into the
  game directory.
- **Outfitter:** wear a cosmetic look over the armor you actually have; stats stay on the equipped item.
- **Console:** the engine console with a command list, plus a Cheats tab whose buttons run registered commands.
- **Crash reports:** an unhandled crash writes a minidump and register summary to `crashes\` in the working
  directory (the game folder when launched through Steam or GOG).
- KOTOR 1 and KOTOR 2 (see [Status](#status)).

**Optional DLAA.** NVIDIA DLAA (DLSS anti-aliasing) exists only as an optional source build. It needs an RTX card
and NVIDIA's own Streamline runtime DLLs, which you download yourself; they are never committed or shipped here.
See [docs/BUILDING.md](docs/BUILDING.md#optional-dlaa-build).

## Install (Windows 10/11 x64)

1. Download `kotor-modern-patcher-win64.zip` from the [Releases](https://github.com/dr-blitz/kotor-modern/releases) page and extract it to a folder
   you will keep. Optionally check it against the `.sha256` file beside it
   (`Get-FileHash .\kotor-modern-patcher-win64.zip -Algorithm SHA256`).
2. Close the game, then double-click **`Patch-KOTOR.bat`** and choose **1**. It finds Steam and GOG installs of
   KOTOR 1 and 2 by itself; for another copy, type its folder (the one containing `chitin.key`).
3. Start the game from Steam or GOG as usual. Press `F1` or `Insert` in game for the settings panel.

**What it changes.** In the game folder, the original `swkotor.exe` (KOTOR 2: `swkotor2.exe`) is backed up to
`_vanilla_backup\` with SHA-256 hashes and replaced by this engine under the same name. The engine's runtime DLLs,
`shaderpack.erf` and a starting `reone.cfg` are added. Every deploy action is recorded in
`_vanilla_backup\deploy.json`. On uninstall, the current `reone.cfg`, `mods.json` and `outfits.json` are preserved
under `%LOCALAPPDATA%\kotor-modern\<gameId>`; data saved by older builds under `%LOCALAPPDATA%\kotor-engine`
is reused.

**Status and uninstall.** In `Patch-KOTOR.bat`: **2** reports whether the patch is deployed and intact, **3**
restores the vanilla game (backups are hash-checked and unchanged added files are removed; changed files are
preserved and reported), **4** previews an install without writing anything. User settings, mod load order and
outfits are retained for the next install.

**Steam "Verify integrity of game files" / GOG "Verify/Repair"** puts the original executable back behind the
patch's files. Run `Patch-KOTOR.bat` and choose **2**: it names that state and prints the repair command, or
choose **1** to deploy again.

The patcher can also be run directly: `install-steam-patcher.ps1` with `-Status`, `-Uninstall`, `-DryRun`,
`-Game k1|k2`, `-GamePath <folder>` or `-WindowMode borderless|fullscreen|windowed`.

## Controls

| Key | Action |
|---|---|
| `F1` or `Insert` | open or close the settings panel |
| `Esc` | game menu; closes the panel when it is open |

Everything else uses the original game's bindings.

## Troubleshooting

- **The game still looks like the old engine, or there is no panel.** The store restored the original
  executable. Run `Patch-KOTOR.bat`, choose 2, and follow the repair line, or choose 1 again.
- **A crash.** A dump and register summary land in `crashes\` under the process working directory. Steam and GOG
  start the game with the install folder as that directory; `engine.log` is written there too. Please attach both
  to an issue.
- **Wrong monitor or resolution.** Change the resolution on the panel's Display tab, or start with
  `--windowmode windowed`.
- **Audio or movies.** The release carries OpenAL Soft and FFmpeg; no codec pack is needed.
- **Something looks wrong after an update.** Restore the vanilla game (menu 3), let the store verify the files,
  then install again. Your settings and user-created mod/outfit data remain under `%LOCALAPPDATA%\kotor-modern`.

## Status

- **KOTOR 1** is the supported path.
- **KOTOR 2** starts and plays the early modules; a full playthrough has not been signed off. See
  [docs/KOTOR2.md](docs/KOTOR2.md).
- Not every shipped script routine is implemented (some widescreen-only UI calls and parts of the minigames).
  Original saves work; if a save uses something the engine does not support yet, loading fails with an error
  instead of corrupting your save.
- There is no MSAA; anti-aliasing is FXAA plus sharpening. On HiDPI/4K displays, pass `--fullresworld` to render
  the 3D scene at native display pixels instead of upscaling from the logical render size.

## Documentation

- [Building from source](docs/BUILDING.md)
- [Visual benchmark suite](docs/BENCHMARKS.md)
- [KOTOR 2 notes](docs/KOTOR2.md)
- [Contributing](CONTRIBUTING.md) and [security policy](SECURITY.md)
- [Third-party credits and licenses](CREDITS.md), [authors](AUTHORS.md)
- Engine options: [doc/engine-options.md](doc/engine-options.md); upstream developer notes in [doc/](doc/)

## Credits and license

This is a fork of [reone](https://github.com/modawan/reone) (modawan), which continues
[seedhartha/reone](https://github.com/seedhartha/reone); the Odyssey reimplementation underneath is their work
and that of the contributors listed in [AUTHORS.md](AUTHORS.md). The modernization work, patcher, settings
panel, benchmark suite, and release tooling are maintained in this repository. Bundled and linked libraries keep
their own licenses, listed in [CREDITS.md](CREDITS.md).

Licensed under the **GNU GPL v3.0** ([COPYING](COPYING)). The source for every release is this repository.
