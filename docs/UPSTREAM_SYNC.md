# Upstream sync policy

`kotor-modern` forks [modawan/reone](https://github.com/modawan/reone) at commit `5d6371125` (`[gui] Fonts: fall back to the named font when its variant can't draw`).

Keeping this fork rebasable matters more than short-term convenience. A renderer rewrite or tangled edits in gameplay code would cut us off from upstream bugfixes and story-script progress.

## Current fork surface (checked against `5d6371125` on `main@a15b8c663`)

Total diff from upstream `5d6371125`: **216 files changed, +12,860 / -693 lines** (including new files under `modern/`, `docs/`, `glsl/`, and `test/`).

Most churn in existing upstream files is concentrated in a small set:

| Modified upstream file | +/- lines | Why it changed | Isolation plan |
|---|---|---|---|
| `src/libs/game/game.cpp` (+ `game.h`) | +471 / -7 (+56) | Modern options wiring, automation console commands, watermark, camera/minigame hooks | Split console commands and modern menu hooks out into dedicated translation units (`modernpanel.cpp`, `console*`) |
| `src/libs/scene/render/pipeline/pbr.cpp` (+ `pbr.h`) | +300 / -24 (+70) | Shadow softness, contact shadows, SSGI, saber light, material detail, velocity/jitter | Keep all rendering extensions behind `IRenderPipeline` / `ISceneGraph` interfaces and isolated passes |
| `src/libs/resource/director.cpp` (+ `director.h`) | +178 / -31 (+60 / -1) | Loose-folder `mods/` overlay and `mods.json` load order | Candidate to upstream once hardened |
| `src/apps/engine/optionsparser.cpp`, `engine.cpp`, `options.h` | +363 / -12 | CLI flags, frame trace hooks, graphics options | Group fork-only flags cleanly in a helper rather than interleaving upstream option parsing |
| `src/libs/system/crashreport/windows.cpp` | +103 / -0 | Minidump and crash diagnostics on Windows | Candidate to upstream |
| `src/libs/game/object/creature.cpp` | +99 / -3 | Subsurface skin tag hints and saber dynamic light emission | Move skin/emissive hints behind data or scene node attributes |
| `src/libs/scene/graph.cpp` | +48 / -22 | Frame pass plumbing | Keep minimal and behind `ISceneGraph` |
| `src/libs/gui/gui.cpp` | +57 / -39 | High-DPI / aspect/anchor rules and classic preview look | Already mostly self-contained |

## Rules for keeping rebases clean

1. **Stay behind pipeline and engine interfaces.** New rendering passes, shaders and post-processing hooks live in dedicated files (`src/libs/graphics/`, `src/libs/scene/render/`) and attach through `IRenderPipeline` / `ISceneGraph`, not `game.cpp` or `creature.cpp`.
2. **Small, topical commits.** No squashed multi-thousand-line drops (`9ecddfba5`-style) on `main`. Every PR focuses on one concern so commits can be dropped or reordered cleanly during rebase.
3. **Classic mode isolation.** Any shader or pipeline branch added for `--lighting 1` must leave the `--lighting 0 --pbr 0` path untouched.
4. **Monthly rebase cadence.** Rebase onto `modawan/reone` `main` once a month in a dedicated `chore/rebase-YYYYMM` branch, verify the full test suite and benchmark harness, and record conflicts below before merging.

## Candidates to upstream to `modawan/reone`

General improvements that are not specific to `kotor-modern`'s look belong upstream so we stop carrying them as diff:

- Loose-folder `mods.json` / mod-settings parser fixes (`src/libs/resource/modsettings.cpp`, overlay hardening).
- Windows minidump / crash reporting (`src/libs/system/crashreport/windows.cpp`).
- Light attenuation falloff (`r^2 / (r + d)^2` reaching zero at `radius`) and light radius culling once landed in Phase 1.

## Rebase log

| Date | Target upstream commit | Result | Conflict files | Notes |
|---|---|---|---|---|
| 2026-12-01 | `5d6371125` | Baseline fork point | — | Initial public baseline (`main@a15b8c663`) |
