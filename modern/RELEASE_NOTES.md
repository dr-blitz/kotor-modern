# kotor-modern 0.2.0

A 64-bit Windows engine for **Star Wars: Knights of the Old Republic** and **KOTOR II: The Sith Lords**,
packaged as a patcher for retail Steam and GOG installs. Unofficial, GPL-3.0, no game files included.

0.2.0 improves image quality on the existing OpenGL renderer, hardens the mod manager, adds a way to install
TSLPatcher-style mods without touching the game folder, fills in the remaining minigame script routines, and ships
two experimental, opt-in ray-tracing passes. If you are on 0.1.0, extract 0.2.0 to its own folder, run its
`Patch-KOTOR.bat`, choose `3` to restore the vanilla game, then choose `1`.

## New in 0.2.0

### Graphics

- **Quality presets.** `Low`, `Medium`, and `High` buttons on the Graphics tab (or `--quality low|medium|high`).
  `Low` is the classic renderer with FXAA; `Medium` and `High` use modern lighting with TAA, and `High` adds 1.5x
  render scale, bounce light, contact shadows, and 4096 shadow maps. Every setting can still be changed afterwards.
- **Temporal anti-aliasing.** HDR TAA with motion vectors, on by default with modern lighting (`TAA` checkbox,
  `--taa`), aimed at the shimmer of grass, grates, and other alpha-tested detail.
- **Render scale.** Render the 3D scene at 1.0x to 2.0x internally (`Render scale` slider, `--render-scale`).
- **Auto exposure.** Clamped automatic exposure for modern lighting (`Auto Exposure` checkbox, `--auto-exposure`).
- **Lighting.** Lightmapped rooms keep their baked indirect shadows while dynamic lights (lightsabers, blaster
  bolts) are lit and shadowed separately, with a windowed light falloff.
- **Effects.** HDR soft particles that fade where they meet geometry, particles lit by dynamic lights, lit
  lightsaber trails, and rain where a module script turns it on (`EnableRain`).
- **Per-texture material overrides.** `materials.json` is now included and deployed beside the engine; it tunes
  PBR material values per texture. A mod folder can carry its own `materials.json`, merged in load order.

### Mods

Mod support is organized in three tiers. Details and the compatibility matrix are in `docs/MOD_SUPPORT.md` in the
repository.

- **Tier A: pre-patched installs.** For overhaul mods that patch `.2da`, `dialog.tlk`, or module files (TSLRCM,
  M4-78EP, K1CP), copy an unpatched game folder (if you already patched it, restore it with menu `3` first, or
  use Steam/GOG verify), install the mod into the copy, then run `Patch-KOTOR.bat`, choose `1`, and type that
  copy's folder. Start the game from the copy. Verified on KOTOR 2 by copying the TSLRCM + M4-78EP Steam Workshop
  files (`dialog.tlk`, `override`, `modules`, `lips`) into a copy of the game (Telos, Nar Shaddaa, Ebon Hawk, and
  M4-78 modules load and render), with Workshop HD texture packs for Nar Shaddaa, the Ebon Hawk, and lightsabers
  stacked on top as `mods\` folders. The engine does not read Steam Workshop subscriptions directly; copy a
  Workshop mod's files into the copied game folder yourself. K1CP has not been verified yet.
- **Tier B: mod manager hardening.** Loose-file mods in `mods\` are scanned without crashing on unreadable or
  vanishing files, duplicate files inside one mod resolve the same way every time, a mod that fails to mount is
  marked `[ERROR: ...]` in the Mods tab and `mods list` instead of blocking the others, and collisions are
  detected by resource name across subfolders. A file that disappears while playing falls back to the next source.
  The new console command `whichres <name.ext>` lists every source of a resource with the winner first. Community
  `.txi` files with blank lines or keys without values no longer read out of bounds.
- **Tier C: install TSLPatcher-style mods into the mod manager.** In the settings panel, open **Mods** and expand
  **Install TSLPatcher / HoloPatcher Mod (Tier C)**. Enter the path to a HoloPatcher executable that accepts the
  `--game-dir`, `--tslpatchdata`, and `--install` command-line options (not included; you supply it), the mod's
  folder or its `tslpatchdata` folder, and a name for the new mod. **Install to Mods** runs the patcher against a
  temporary copy of a few base files, never against your game folder, and saves only the changed files as a new
  mod under `mods\`. Enable it in the load-order table and restart the game. Mods that change `dialog.tlk` or
  module files still need Tier A; the panel warns when that happens.

### Gameplay and scripts

- **Minigames.** The last eleven minigame (`SWMG_*`) script routines that still stopped scripts are implemented,
  and `SWMG_PlayerApplyForce` now pushes the swoop bike sideways and up.
- **KOTOR 2 swoop upgrade screen.** Fit swoop upgrades from your inventory with a 3D preview of the bike; cancelling
  returns the items.
- **KOTOR 2 script gaps.** `GetLastRespawnButtonPresser`, `ShowDemoScreen`, and `SetInputClass` no longer stop the
  calling script.

### Patcher

- A deploy now refuses to run when the game executable is already a 64-bit engine but no deploy is recorded, so a
  backup can never overwrite the only vanilla copy. Restore the vanilla file with Steam or GOG first.
- Uninstall keeps `engine.log` and the `crashes\` folder under `%LOCALAPPDATA%\kotor-modern\k1\` or `k2\` (in
  `logs\` and `crashes\`, timestamped), so you can still attach them to a report.

### Experimental: ray-traced shadows and reflections (off by default)

Two DXR 1.1 passes on top of the OpenGL renderer, for testing only. They need Windows, a GPU and driver with
D3D12 DXR tier 1.1 on the same adapter as the game, and modern lighting with the PBR pipeline on (the default).
They were tested on one NVIDIA GPU only. Turn them on with `RT Dynamic Shadows (DXR)` and `RT Reflections (DXR)`
on the Graphics tab, or `--rt-shadows 1` / `--rt-reflections 1`. The checkboxes are disabled, with the reason
shown, when modern lighting is off; on hardware without DXR 1.1, ticking one turns both off and disables them with
the reason. Any failure while playing turns them off for the session with one warning. The quality presets switch
them off.

- **RT shadows** for up to four dynamic point lights (lightsabers, blaster bolts). Cost on an RTX 5070 Ti: about
  +0.5 to +1.1 ms per frame at 720p and +0.8 to +2.3 ms at 1440p, plus a 170 to 235 ms stall on the first frame
  of every area. The difference was visible above noise in only one of four test scenes (a lightsaber corridor),
  and there it is subtle, because baked lightmaps already carry most shadows.
- **RT reflections** on glossy and metallic surfaces (roughness up to 0.55). Cost: about +1.2 to +1.4 ms per
  frame at 1440p. Most vanilla textures are treated as rough, so the change over the existing reflections is small
  unless `materials.json` or a mod lowers roughness on a surface.

### Vulkan probe

`--renderer vulkan` (or `renderer=vulkan` in `reone.cfg`) only checks Vulkan support and writes the result to
`engine.log`. The game still renders with OpenGL; there is no Vulkan renderer in this release.

## Also included (from 0.1.0)

- **64-bit native engine** running as `swkotor.exe` / `swkotor2.exe`, with no wrapper DLL or injected overlay.
- **Borderless and widescreen**: any resolution, UI aspect policies, and HUD anchoring for 16:9 and 21:9.
- **Modern lighting**: HDR with ACES tone mapping, PBR materials, bounce light (SSGI), soft and contact shadows,
  and bloom, with classic rendering one toggle away.
- **SWTOR-style Outfitter**, **mod manager**, **in-game console and cheats**, and the **settings panel**
  (`F1` / `Insert`), saved to `reone.cfg`, `mods.json`, and `outfits.json`.
- **Steam and GOG support** with auto-detection or any manual install path.

## Install

1. Extract the zip to a folder you will keep.
2. Close the game, then double-click `Patch-KOTOR.bat`.
3. Press `1`, then Enter to auto-detect the game (or type the folder containing `chitin.key` and press Enter).

Start the game from Steam or GOG as usual and press `F1` or `Insert` for the settings panel. Before modifying
anything, the patcher backs up the original executable into `_vanilla_backup\` with SHA-256 checksums.

## Uninstall

Double-click `Patch-KOTOR.bat` and choose `3`. Backed-up files are hash-checked and restored, and added files are
removed. Your `reone.cfg`, `mods.json`, and `outfits.json`, plus `engine.log` and crash dumps, are preserved under
`%LOCALAPPDATA%\kotor-modern\` for future installs. Use menu `2` to check deploy status and menu `4` for a dry-run
preview.

If Steam ("Verify integrity of game files") or GOG ("Verify/Repair") restores the original executable, run
`Patch-KOTOR.bat` and choose `2` to inspect, then `3` and `1` to re-deploy.

## Requirements

Windows 10 or 11 (x64) and a retail copy of KOTOR 1 or KOTOR 2 from Steam or GOG. All required runtime DLLs are
included in the zip. Optional: the ray-traced passes need a D3D12 DXR 1.1 capable GPU, and Tier C needs a
HoloPatcher executable you provide.

## Known limits

- **No full playthrough sign-off yet.** Every KOTOR 1 story checkpoint from the Endar Spire to the Star Forge loads
  in an automated run (36 of 36 modules), but a complete human playthrough, including the timed swoop races, has
  not been signed off. KOTOR 2 plays the early modules and the verified TSLRCM and M4-78EP areas, also without a
  full playthrough. Please report issues, with `engine.log` if you can.
- **Tier C is new.** It is covered by automated tests but has not yet been run from the panel against a real
  HoloPatcher build. Tier B and Tier C mods cannot add `dialog.tlk` strings or module files; use Tier A for those.
  The patcher only sees `chitin.key`, `dialog.tlk`, and `patch.erf`, not the game's data archives or your existing
  `override` folder, so mods that merge into vanilla `.2da` or GFF files may fail or replace other mods' changes;
  use Tier A for those too.
- **Ray tracing is a prototype.** Off-screen objects cast no RT shadows, swaying meshes are traced in their rest
  pose, penumbrae can be speckled, and only NVIDIA hardware was tested.
- **No upscaling.** NVIDIA DLAA is only available as an optional source build using NVIDIA's Streamline runtime
  DLLs, which are not included in this release.
- **No MSAA.** Anti-aliasing uses TAA, FXAA, and sharpening.
- **Incomplete script coverage.** Some widescreen-specific UI routines are still missing upstream and here.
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
