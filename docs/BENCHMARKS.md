# Visual benchmark suite

Scripted camera shots through curated KOTOR scenes, run under a classic profile, a tuned `showcase` profile and
single-feature A/B profiles, with frame-time statistics and a full-screen before/after viewer. Everything writes
below `modern\run\benchmark\`; the game folder is only read.

It drives `engine.exe` with the built-in automation console: each scene script warps into a module, settles,
frames two or three viewpoints with a free camera and `capture`s them at 1920x1080 while `--frametrace` records
the frames. Captures are converted to PNG, every run's captures are diffed against the classic profile's same
viewpoint, and the matrix is wrapped in a machine-readable `summary.json` plus `report.html`.

## Requirements

- A built `build-x64\bin\engine.exe` with `shaderpack.erf` beside it (`modern\build-x64.ps1`).
- A retail KOTOR install: pass `-GamePath` or set `KOTOR_GAME`, otherwise Steam and GOG installs are searched.
- Windows with a GPU that runs the engine headless. Nothing is compiled by the suite.

## Use

```powershell
# gate: the first two scenes, classic against showcase; exit 0 means captures and traces are sound
.\modern\benchmark-suite.ps1 -Quick

# full sweep: every scene under classic, showcase and the A/B profiles that scene declares, then the report
.\modern\benchmark-suite.ps1

# one profile pair, one scene
.\modern\benchmark-suite.ps1 -Profiles classic,showcase -Scenes 02-dark-saber

# against an earlier run: the frame-time table gains a delta column
.\modern\benchmark-suite.ps1 -Quick -CompareWith .\modern\run\benchmark\<earlier-stamp>

# print the plan only
.\modern\benchmark-suite.ps1 -DryRun
```

`report.html` is generated automatically; rebuild it after the fact with

```powershell
.\modern\benchmarks\build-report.ps1 -RunDir .\modern\run\benchmark\<stamp>
```

The report references the PNGs by relative path, so it stays small (about 50 KB); open it from inside the run
folder, or move the run folder as a whole. No server, no network.

## Profiles

`classic` is `--pbr 0 --lighting 0`, the baseline every other profile is diffed against. `showcase` is the best
in-game look; its flags are the single list at the top of `benchmark-suite.ps1`, and the same values are what
`install-steam-patcher.ps1` writes to `reone.cfg`. Each A/B profile is generated from that list with one feature
off:

| Profile | Differs from showcase |
|---|---|
| `showcase` | `--pbr 1 --lighting 1 --exposure 0.2 --ssao 1 --ssr 0 --bloom 1 --fxaa 1 --sharpen 1 --shadowres 2 --shadowsoftness 1.5 --ssgi 1.5 --contactshadows 1 --materialdetail 1.3 --parallax 1 --subsurface 0.8 --saberlight 1.25` |
| `showcase-noshadowsoft` | `--shadowsoftness 0` (plain filtered edge) |
| `showcase-nogi` | `--ssgi 0` (no bounce light) |
| `showcase-nocontact` | `--contactshadows 0` |
| `showcase-nosss` | `--subsurface 0` |
| `showcase-noparallax` | `--parallax 0 --materialdetail 0` |
| `showcase-nosaber` | `--saberlight 0` |

An engine built before a flag exists answers `unrecognised option`; the suite drops that pair, retries, and
records it under `Dropped flags` in the report and `UnsupportedFlags` in `summary.json`.

## Scenes

A scene script starts with a comment header (lines beginning `#` are skipped by the engine) that the suite and
report read:

```
# title: ...      heading in the report
# shows: ...      which features the scene is built to show
# look: ...       what to look at in the pictures
# compare: showcase-nosss, showcase-nogi     the A/B profiles to run besides classic and showcase
```

| Script | Module | Shows |
|---|---|---|
| `01-outdoor-sun-shadows` | `danm13` | a landed ship's long evening shadow over the paving, soft penumbra, a companion's contact shadow |
| `02-dark-saber` | `tar_m03aa` | a lit lightsaber as a colored point light in a dark corridor |
| `03-face-closeup` | `danm14aa` | face close-ups against the low sun: skin subsurface scattering |
| `04-surface-relief` | `danm13` | paving and wall panels at grazing angles: parallax and detail normals |
| `05-colour-bounce` | `tar_m02ae` | bounce light from the cantina's ceiling lamp, neon signs and glow strips |

Scenes use a free camera, so the HUD is not drawn. Companions are spawned with `spawncreature p_bastilla 9001`,
selected with `selectobjectbyid` and placed with `setposition`. A lit lightsaber needs the `lightsabers <1|0>
[item_tpl]` console command: it equips the template in the right hand and powers it (wait a few frames after the
equip before powering). Modules that open with a conversation are skipped with `autoskipenable` plus
`autoskipentries` and `autoskipreplies`.

Known limits: skinned character bodies cast no shadow map in this engine, so characters show only the small
shadows of their non-skinned parts and the contact-shadow term; the large cast shadows come from ships, walls and
props. Blaster-bolt light is not captured: a scripted attack needs a hostile target, which raises the
auto-pause tutorial popup in the frame. If a module is patched and a framing moves, re-record it with
`camera free`, `campos`, `camlook` and `camstatus`.

## Report viewer

Click any shot for the full-window viewer.

| Key / mouse | Action |
|---|---|
| left / right | previous / next viewpoint |
| up / down, or 1-9 | choose the comparison: classic against showcase first, then each A/B profile against showcase |
| Space | swap the two sides |
| wheel | zoom around the cursor, both sides together; pixels are shown 1:1 and unsmoothed from 2x |
| drag | pan, both sides together |
| Z / 0 | toggle 1:1 pixels / fit |
| drag the handle | move the before/after split |
| Esc | close |

The frame-time table lists FPS, average, p95, p99 and 1% low per scene and profile. 1% low includes capture and
scene-load stalls, so it reads far below the average; compare profiles within a scene.

## What the gate checks

`-Quick` (or any run) fails, exit code 1, when a run times out, exits non-zero, produces fewer captures than its
script has `capture` lines, produces a capture of the wrong size or one that is black, or leaves a frame trace
with fewer than 60 frames. FPS itself is machine-dependent, so it is reported but not gated.

## Output layout

```text
modern\run\benchmark\<stamp>\
  summary.json                 provenance, scene headers, per-run metrics, pixel diffs, gate verdict
  report.html                  scenes, thumbnails, viewer, frame-time table
  <profile>\<scene>\
    engine.log                 engine output log
    trace.json                 Chrome frame-time trace
    meta.json                  per-run flags and exit status
    shots\*.png, *.tga         captured viewpoints
```

The engine runs with `--headless 1 --vsync 0 --maxfps 0`, so frame times are the renderer's own and no window
steals focus. Saves, `reone.cfg`, logs and captures all land in the run folder.
