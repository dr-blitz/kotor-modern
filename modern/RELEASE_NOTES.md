# kotor-modern 0.1.0

A 64-bit Windows engine for **Star Wars: Knights of the Old Republic** and **KOTOR II: The Sith Lords**,
packaged as a patcher for retail Steam and GOG installs. Unofficial, GPL-3.0, no game files included.

This is the first public release. Instead of hooking the original 32-bit DirectX 8 executable, it replaces it
with a native 64-bit OpenGL engine fork of [reone](https://github.com/modawan/reone), handling display modes,
widescreen UI scaling, and modern lighting directly.

## What is included

- **64-bit native engine.** Runs directly as `swkotor.exe` / `swkotor2.exe` without a `dinput8.dll` wrapper or
  injected overlays.
- **Borderless and widescreen.** Arbitrary render resolutions, UI aspect policies, and HUD anchoring so the 4:3
  interface stays usable on 16:9 and 21:9 screens. Switch between fullscreen, borderless, and windowed live.
- **Modern lighting pipeline.** HDR rendering with ACES tone mapping, PBR materials, screen-space bounce light
  (SSGI), PCSS soft shadows, contact shadows, and bloom, with classic rendering one toggle away.
- **SWTOR-style Outfitter.** Wear a cosmetic look over your equipped armor while keeping its stats. Saved per
  character in `outfits.json`.
- **Mod manager.** Keep mods in separate folders and set their load order without copying files into the game
  directory. File conflicts between enabled mods are shown in the panel.
- **In-game console and cheats.** Access the engine console and command list, plus a Cheats tab wired directly
  to the registered commands.
- **Settings panel (`F1` / `Insert`).** Display, graphics, Outfitter, mods, console, cheats, camera, and
  performance in one overlay, saved to `reone.cfg`.
- **Steam and GOG support.** Auto-detects Steam libraries and GOG installs, or accepts any manual install path.

## Install

1. Extract the zip to a folder you will keep.
2. Close the game, then double-click `Patch-KOTOR.bat`.
3. Press `1`, then Enter to auto-detect the game (or type the folder containing `chitin.key` and press Enter).

Start the game from Steam or GOG as usual and press `F1` or `Insert` for the settings panel. Before modifying
anything, the patcher backs up the original executable into `_vanilla_backup\` with SHA-256 checksums.

## Uninstall

Double-click `Patch-KOTOR.bat` and choose `3`. Backed-up files are hash-checked and restored, and added files are
removed. Your `reone.cfg`, `mods.json`, and `outfits.json` are preserved under `%LOCALAPPDATA%\kotor-modern\`
for future installs. Use menu `2` to check deploy status and menu `4` for a dry-run preview.

If Steam ("Verify integrity of game files") or GOG ("Verify/Repair") restores the original executable, run
`Patch-KOTOR.bat` and choose `2` to inspect or `1` to re-deploy.

## Requirements

Windows 10 or 11 (x64) and a retail copy of KOTOR 1 or KOTOR 2 from Steam or GOG. All required runtime DLLs are
included in the zip.

## Known limits

- **No upscaling.** NVIDIA DLAA is only available as an optional source build using NVIDIA's Streamline runtime
  DLLs, which are not included in this release.
- **KOTOR 2 is less tested.** TSL boots and plays through the early modules, but a full playthrough has not been
  verified yet; please report any issues you hit.
- **Incomplete script coverage.** Some widescreen-specific UI routines and minigame physics behaviors are still
  missing upstream and here.
- **No MSAA.** Anti-aliasing uses FXAA plus sharpening.
- **Original saves.** Saves from the original engine load; if a save uses something the engine does not support
  yet, loading fails with an error instead of corrupting your save.

## Credits and license

`kotor-modern` is a fork of [reone](https://github.com/modawan/reone) (modawan), continuing
[seedhartha/reone](https://github.com/seedhartha/reone). The Odyssey reimplementation underneath is their work;
the modernization work, patcher, and settings panel are maintained in this repository.

Bundled third-party libraries keep their own licenses: SDL3, OpenAL Soft, FFmpeg, Boost, fmt, Dear ImGui, GLM,
GLAD, stb, libmad, and cmudict (see `THIRD_PARTY_LICENSES.txt` inside the archive). *Star Wars* and *Knights of
the Old Republic* are trademarks of their respective owners; no game data is redistributed.

Licensed under **GPL-3.0** - see `COPYING` in this repository (`LICENSE` in the release zip).

## Verify your download

```powershell
Get-FileHash .\kotor-modern-patcher-win64.zip -Algorithm SHA256
```

Compare the hash with the `.zip.sha256` file beside this release, and check extracted files against
`SHA256SUMS.txt` inside the archive.
