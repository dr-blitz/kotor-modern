# kotor-modern-patcher 0.1.0

A 64-bit native engine for **Star Wars: Knights of the Old Republic** (2003) and **Knights of the Old Republic
II: The Sith Lords**, delivered as a one-click patcher for a retail Steam or GOG install. Unofficial,
GPL-3.0, no game files included.

This is the first public release. It ports the games onto a modern renderer instead of hooking the shipped
32-bit executable, so the frame pacing, resolution handling and effects are the engine's own work rather than
something injected into a DirectX 8 binary.

## What you get

- **64-bit native engine.** No dinput8 proxy, no injected overlay, no 32-bit address-space ceiling.
- **Borderless and widescreen.** Arbitrary render sizes, an aspect policy, and HUD anchoring that keeps the
  4:3-authored interface usable on a 16:9 or 21:9 screen. Fullscreen, borderless or windowed, changed live.
- **Re-rendered lighting.** HDR pipeline with tonemapping, PBR materials, screen-space global illumination,
  PCSS soft shadows and bloom, with classic rendering as a one-switch fallback.
- **SWTOR-style Outfitter.** Wear any look over the armour you actually have. Stats stay on the equipped item;
  the outfit is saved per character in `outfits.json`.
- **Mod manager.** Mods live in their own folders and mount in a chosen order, without copying files into the
  game directory. Collisions are listed before they bite.
- **Visual console.** The engine console with its command list, plus a cheats tab whose buttons map to the
  registered commands.
- **Settings panel (F1).** Display, graphics, camera feel, mods, console, cheats and performance in one place,
  saved to `reone.cfg`.
- **Steam and GOG support.** The patcher finds either install by itself and can be pointed at a second copy.

## Install in 30 seconds

1. Extract the zip anywhere.
2. Double-click `Patch-KOTOR.bat`.
3. Press `1`, then Enter to let it find the game. If it finds nothing, type the folder that holds `chitin.key`
   and press Enter.

Then start the game from Steam or GOG as usual and press `F1`. The patcher backs the original executable up to
`_vanilla_backup\` with SHA-256 hashes before touching anything, and the same menu restores it.

## Uninstall in 30 seconds

Double-click `Patch-KOTOR.bat`, choose `3`. Every backed-up file is hash-checked and restored, and everything
the patch added is removed. Menu `2` reports the state of the install if you are unsure; menu `4` previews an
install without writing anything.

A store file check (Steam "Verify integrity of game files", GOG "Verify/Repair") puts the vanilla executable
back too. Run the patcher again afterwards.

## Requirements

Windows 10 or 11, x64. A retail KOTOR 1 or KOTOR 2 from Steam or GOG. No separate runtime install is needed;
the archive carries its own libraries.

## Known limits

- **No upscaling.** DLAA (NVIDIA's anti-aliasing) exists only as an optional source build that needs NVIDIA's own
  runtime DLLs, which are not part of this release.
- **KOTOR 2 is playable but less travelled.** The TSL path is implemented and boots, yet a full TSL
  playthrough has not been signed off; expect rough edges past the first modules and report them.
- **Not every shipped script routine is implemented.** Missing Widescreen-only UI calls and a few minigame
  physics gaps exist upstream and here; contribs are welcome.
- **No MSAA.** Anti-aliasing is FXAA plus sharpening.
- Saves written by the original engine are read; a save the patched engine cannot represent aborts loudly
  instead of corrupting state.

## Credits and license

The engine is a fork of [reone](https://github.com/modawan/reone), the continuation of
[seedhartha/reone](https://github.com/seedhartha/reone). The reone authors built the Odyssey reimplementation
this rests on; the modernization fork, the patcher and the panel are dr-blitz's.

Bundled third-party libraries keep their own licenses: SDL3, OpenAL Soft, FFmpeg, Boost, fmt, Dear ImGui,
libbacktrace and cmudict. Star Wars and Knights of the Old Republic are trademarks of their respective owners;
no game data is redistributed.

Everything here is **GPL-3.0** — see `LICENSE`. Sources ship with each release.

## Verify your download

```
Get-FileHash .\kotor-modern-patcher-win64.zip -Algorithm SHA256
```

Compare the result with the `.zip.sha256` file published beside this release, and each entry with the
`SHA256SUMS.txt` inside the archive.
