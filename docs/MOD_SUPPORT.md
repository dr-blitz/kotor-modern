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

**Verification status:**

- **Retail KOTOR 1 + Tier B loose mods:** Unit tests and `modern/test-mods-smoke.ps1` are verified against an unmodified retail KOTOR 1 install.
- **Retail KOTOR 2 + TSLRCM & M4-78EP (`1402798020`):** Verified live via `modern/test-tier-a.ps1` using an isolated temporary overlay built from read-only retail and Workshop folders (`dialog.tlk`, `override/`, `modules/`, `lips/`), with `whichres appearance.2da` confirming patched override resolution, zero `FATAL` errors, and zero `RoutineNotImplementedException` throws:
  - *Capture-verified (non-black headless 1280×720 renders):* `201tel` (Telos Citadel Station), `301nar` (Nar Shaddaa Landing Pad), `003ebo` (Ebon Hawk), and M4-78EP `801dro`, `802dro`, `803dro`.
  - *Load-verified intro cutscene modules:* `101per` and `001ebo` load cleanly (`Module '<name>' loaded in <n> ms`) with zero script routine errors; on bare console `warp` from the main menu (no created PC), their `OnEnter` scripts hold `GlobalFade` (`SetFadeUntilScript()` / dialog fade holds), so `test-tier-a.ps1` exercises them after capturing the playable areas.
- **Stacked Tier A + Tier B HD texture packs:** Verified live in `test-tier-a.ps1` Scenario 2 by mounting Steam Workshop `575834077` (Nar Shaddaa HD), `583882397` (Ebon Hawk HD), and `511658857` (HD Lightsabers) via `--modsdir` / `--modsfile` on top of TSLRCM + M4-78EP (`whichres` confirmed each mod serves its target textures; `301nar` and `003ebo` rendered non-black; `001ebo` loaded cleanly). Community `.txi` files containing blank lines or bare keys without values (such as `blending`, `envmaptexture`, `bumpyshinytexture` in `583882397` and `575834077`) now log a `TXI: missing value for '<key>'` warning instead of reading out of bounds (`TxiReader`).
- **Known non-fatal upstream warnings:** Non-fatal upstream MDL loader errors were observed on `s_male02` (`Unsupported controller: type=8 numColumnsBase=9`, loaded in `001ebo` / `003ebo`) and `l_drdprot` (`Unsupported MDL node flags: 25360`, loaded in `802dro`); neither prevented module loading or rendering.
- **KOTOR 1 Community Patch (K1CP):** Not installed locally in this environment and therefore not yet live-verified; full playthrough checkpoint tracking lives in [K1_CHECKPOINTS.md](K1_CHECKPOINTS.md) and [KOTOR2.md](KOTOR2.md).

Reproduce locally without modifying your Steam library:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File modern\test-tier-a.ps1
```

## Tier B — Loose-File Mod Manager (`--modsdir` + `mods.json`)

For loose-file replacements (textures, models, scripts, `.2da`/`.uti`/`.utc` replacements, and PBR material overlays), the engine mounts enabled mod subfolders directly from `--modsdir` (default `<game>/mods`) using the priority order persisted in `--modsfile` (default `mods.json` next to `reone.cfg`), without modifying the game directory.

### Load Order & Mounting

- **Discovery & persistence:** `ResourceDirector::loadMods()` reads `mods.json`, reconciles it against direct non-symlink subfolders in `--modsdir` (`reconcileModSettings`), and mounts enabled mods lowest-priority first so the highest-priority enabled mod wins within `ResourceSourceBucket::LooseDirectory` under `ResourceOwner::Mod`.
- **Canonical cross-subfolder collision detection:** `findCollisions()` (`src/libs/resource/modsettings.cpp`) normalizes every file in enabled mods to `<lowercase_resref>.<canonical_ext>` (`ResourceId`) across all subfolders, ignores non-resource files (no recognized `ResType`) and engine config files (`materials.json`), and deduplicates intra-mod duplicates so a single mod never self-collides.
- **Deterministic intra-mod tie-breaking:** When the same mod ships multiple paths for the same `ResourceId`, `FolderResourceContainer` (`src/libs/resource/container/folder.cpp`) resolves deterministically by `(depth ASC, lowercase generic relative path ASC, absolute path ASC)` and logs a warning naming the shadowed path.
- **Crash-proof filesystem handling & runtime fallback:** Folder enumeration uses `std::error_code` and `directory_options::skip_permission_denied`, skipping symlinks and non-regular files. If a winning mod file becomes missing or unreadable at read time, `Resources::find()` warns and falls back to lower-priority sources; an unreadable non-mod winner fails the lookup with `ResourceReadException` (upstream semantics).
- **Per-mod mount isolation:** `ResourceDirector::mountMods()` isolates per-mod failures into `ModStatus::mountError` (surfaced in the Modern panel Mods tab and `mods list` as `[ERROR: <reason>]`) so one failing mod does not block other mods from mounting. Note that `scanMods()` prunes folders already missing on disk during discovery; `mountError` records folders that vanish or fail between discovery and remount.
- **PBR material override overlays:** `ResourceDirector::reloadMaterialOverrides()` loads the base `modern/materials.json` and merges `<modDir>/materials.json` for each enabled mod in mount order (highest priority wins).

### Resource Provenance & Console Diagnostics

Use the engine console (`~` / `--commands-file`) to inspect active mods and resource resolution:

- `mods list` — prints known mods, priority, enabled state, file count, `[ERROR: ...]` if a mount failed, and cross-mod collisions (`collision <resref.ext>: modA > modB (first wins)`).
- `whichres <resref.ext>` (alias for `explain <resref.ext>`) — lists every source holding `<resref.ext>` in resolution order with `[WINNER]` first and folder-relative paths (`-> <relative_path>`). Logs on `LogChannel::Resources` at info, which the default `--logsev info` writes to `engine.log`.
- `mods explain <resref.ext>` — same provenance output logged on `LogChannel::Global`.
- `mods enable <name>`, `mods disable <name>`, `mods up <name>`, `mods down <name>`, `mods reload`, `mods apply`, `mods save` — manage load order and persist `mods.json`.

### Tier B Limits

Tier B performs **loose-file whole-resource replacement and `materials.json` overlays only**. It does not perform in-manager binary patching of `.2da` merges, `dialog.tlk` string appends, or GFF field diffs; mods requiring those operations belong in Tier A.

## Tier C — Integrated In-Manager Patcher (HoloPatcher / TSLPatcher CLI)

Tier C runs an external HoloPatcher/TSLPatcher CLI (`include/reone/resource/modpatcher.h`, `src/libs/resource/modpatcher.cpp`) against an isolated temporary staging copy of the game, extracts only the resulting overlay into `<modsRoot>/<targetModName>`, and reloads the Tier B mod list without touching the retail game directory.

### Workflow

1. Open the Modern panel (`F1`) → **Mods** tab and expand **Install TSLPatcher / HoloPatcher Mod (Tier C)**.
2. Enter:
   - **Patcher CLI exe** — path to your external HoloPatcher/TSLPatcher CLI executable.
   - **Mod folder (tslpatchdata)** — path to the unpacked mod folder or its `tslpatchdata` directory (containing `changes.ini`, detected case-insensitively).
   - **Target mod name** — destination folder name created under `--modsdir`.
3. Click **Install to Mods**. On success, `ResourceDirector::reloadMods()` rescans `--modsdir` so the new overlay appears in the Tier B load-order table; enable it there and restart the engine to reload textures/models.

### Safety & Isolation Guarantees

- **Retail `gameDir` strictly read-only:** Only minimal baseline seed files (`chitin.key`, `dialog.tlk`, `patch.erf`, plus an empty `streamwaves`/`streamvoice` marker directory matching the install) are copied from `gameDir` into a unique temporary staging folder; the patcher never receives `gameDir`.
- **Direct process execution with no shell:** `runPatcherProcess()` invokes the external binary directly via `CreateProcessW` (Windows) or `fork`/`execv` (POSIX) with `--game-dir <staging> --tslpatchdata <dir> --install`, capturing stdout/stderr with a bounded timeout (`120000` ms default) and output cap (`16 MiB`).
- **Baseline seed + diff extraction:** Baseline seed files are FNV-1a hashed before patching; `collectPatchedOverlay()` extracts only newly written `override/` files, a modified `dialog.tlk`, and new/modified `modules/` files into `<modsRoot>/<targetModName>`.
- **Tier B layering boundary:** Tier B currently mounts loose `override/` files and `materials.json` overlays only (`Strings::init` reads the root `dialog.tlk` and `moduleSearchRoots` does not scan `--modsdir`). When a patch extracts `dialog.tlk` or `modules/*` files, `ModPatchResult::extractedRequiresTierALayering` is set and the Mods tab warns that mods modifying `dialog.tlk` or `.mod` archives still require Tier A until Tier B layering is expanded.
- **Non-destructive target handling & cleanup:** `isValidModFolderName()` rejects path traversal and reserved names, `runModPatcher()` refuses to overwrite an existing `<modsRoot>/<targetModName>` directory, an RAII guard (`StagingDirGuard`) clears read-only attributes and deletes the temporary staging folder on every exit path, and failed/empty extractions remove any partial target directory.

### Verification Status

- The external HoloPatcher CLI binary is user-supplied and is not bundled with `kotor-modern`.
- `ModPatcher` unit tests (`tests` and `modern_tests`) verify folder-name validation, `tslpatchdata`/`changes.ini` detection, HoloPatcher CLI argument construction, read-only seed staging and cleanup, diff extraction (`extractedRequiresTierALayering`), non-destructive target handling, and direct process runner capture/timeout behavior; live ImGui button click against an external HoloPatcher CLI binary remains pending a user-supplied CLI binary.
