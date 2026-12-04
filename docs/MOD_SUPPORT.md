# Mod Support Architecture

`kotor-modern` organizes mod support into three tiers so vanilla installs stay untouched while loose-file overrides and full binary overhauls remain predictable and diagnosable.

## Tier A — Pre-Patched Installs (HoloPatcher / TSLPatcher)

Major overhaul mods—such as the KotOR 1 Community Patch (K1CP), The Sith Lords Restored Content Mod (TSLRCM), M4-78 Enhancement Project, and large HD texture packs—require structural edits to binary game assets (`.2da` table row/column merges, `dialog.tlk` string appends, `.gff` field diffs, and `.mod` module archive edits).

Recommended workflow:

1. Copy your clean retail Steam or GOG KOTOR/TSL directory to a separate working folder (keep the retail Steam/GOG directory unmodified).
2. Run HoloPatcher or TSLPatcher against that isolated copy.
3. Launch `engine.exe` pointing at the patched copy:

```powershell
Set-Location .\build-x64\bin
.\engine.exe --game "D:\Games\swkotor-patched"
```

**Verification status:** Unit tests and the headless mod smoke suite (`modern/test-mods-smoke.ps1`) are verified against an unmodified retail KOTOR 1 install; full end-to-end playthrough sign-off of large Tier A overhaul packs (K1CP, TSLRCM, M4-78) is tracked separately in [K1_CHECKPOINTS.md](K1_CHECKPOINTS.md) and [KOTOR2.md](KOTOR2.md).

## Tier B — Loose-File Mod Manager (`--modsdir` + `mods.json`)

For loose-file replacements (textures, models, scripts, `.2da`/`.uti`/`.utc` replacements, and PBR material overlays), the engine mounts enabled mod subfolders directly from `--modsdir` (default `<game>/mods`) using the priority order persisted in `--modsfile` (default `mods.json` next to `reone.cfg`), without modifying the game directory.

### Load Order & Mounting

- **Discovery & persistence:** `ResourceDirector::loadMods()` reads `mods.json`, reconciles it against direct non-symlink subfolders in `--modsdir` (`reconcileModSettings`), and mounts enabled mods lowest-priority first so the highest-priority enabled mod wins within `ResourceSourceBucket::LooseDirectory` under `ResourceOwner::Mod`.
- **Canonical cross-subfolder collision detection:** `findCollisions()` (`src/libs/resource/modsettings.cpp`) normalizes every file in enabled mods to `<lowercase_resref>.<canonical_ext>` (`ResourceId`) across all subfolders, ignores non-resource files (no recognized `ResType`) and engine config files (`materials.json`), and deduplicates intra-mod duplicates so a single mod never self-collides.
- **Deterministic intra-mod tie-breaking:** When the same mod ships multiple paths for the same `ResourceId`, `FolderResourceContainer` (`src/libs/resource/container/folder.cpp`) resolves deterministically by `(depth ASC, lowercase generic relative path ASC, absolute path ASC)` and logs a warning naming the shadowed path.
- **Crash-proof filesystem handling & runtime fallback:** Folder enumeration uses `std::error_code` and `directory_options::skip_permission_denied`, skipping symlinks and non-regular files. If a winning file becomes missing or unreadable at read time, `Resources::findExcludingOwners()` warns and falls back to lower-priority sources.
- **Per-mod mount isolation:** `ResourceDirector::mountMods()` isolates per-mod failures into `ModStatus::mountError` (surfaced in the Modern panel Mods tab and `mods list` as `[ERROR: <reason>]`) so one failing mod does not block other mods from mounting. Note that `scanMods()` prunes folders already missing on disk during discovery; `mountError` records folders that vanish or fail between discovery and remount.
- **PBR material override overlays:** `ResourceDirector::reloadMaterialOverrides()` loads the base `modern/materials.json` and merges `<modDir>/materials.json` for each enabled mod in mount order (highest priority wins).

### Resource Provenance & Console Diagnostics

Use the engine console (`~` / `--commands-file`) to inspect active mods and resource resolution:

- `mods list` — prints known mods, priority, enabled state, file count, `[ERROR: ...]` if a mount failed, and cross-mod collisions (`collision <resref.ext>: modA > modB (first wins)`).
- `whichres <resref.ext>` (alias for `explain <resref.ext>`) — lists every source holding `<resref.ext>` in resolution order with `[WINNER]` first and folder-relative paths (`-> <relative_path>`). Logs on `LogChannel::Resources` (pass `--logch 3` to include `Resources` alongside `Global` in `engine.log`).
- `mods explain <resref.ext>` — same provenance output logged on `LogChannel::Global`.
- `mods enable <name>`, `mods disable <name>`, `mods up <name>`, `mods down <name>`, `mods reload`, `mods apply`, `mods save` — manage load order and persist `mods.json`.

### Tier B Limits

Tier B performs **loose-file whole-resource replacement and `materials.json` overlays only**. It does not perform in-manager binary patching of `.2da` merges, `dialog.tlk` string appends, or GFF field diffs; mods requiring those operations belong in Tier A.

## Tier C — Integrated In-Manager Patcher (Planned)

Automated in-manager execution of HoloPatcher/TSLPatcher patch manifests into isolated per-mod overlay directories is reserved for Tier C and is gated on establishing a verified Tier A compatibility baseline first.
