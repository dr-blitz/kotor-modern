# Visual benchmark suite

Scripted camera shots through curated KOTOR 1 and KOTOR 2 scenes, run under a classic profile, a tuned `showcase`
profile and single-feature A/B profiles, with frame-time statistics, static-camera flicker measurement, baseline image
diffs and a full-screen before/after viewer. Everything writes below `modern\run\benchmark\`; the game folders are only
read.

It drives `engine.exe` with the built-in automation console: each scene script warps into a module, settles, frames
two or three viewpoints with a free camera and `capture`s them at 1920x1080 (or `-Width x -Height`) while
`--frametrace` records frame durations. Non-flicker captures are converted to PNG and diffed against both the
`classic` profile and an optional `-CompareWith` baseline run. Static-camera burst captures (`flicker-01`..`flicker-05`)
are measured for frame-to-frame luminance stability. Everything lands in `summary.json` and `report.html`.

## Requirements

- A built `build-x64\bin\engine.exe` with `shaderpack.erf` beside it (`modern\build-x64.ps1`).
- A retail KOTOR 1 install: pass `-GamePath` or set `KOTOR_GAME`, otherwise Steam and GOG installs are searched.
- An optional retail KOTOR 2 install for `# game: k2` scenes: pass `-Kotor2Path` or set `KOTOR2_GAME`, otherwise
  Steam (`Knights of the Old Republic II` / `swkotor2`) and GOG installs are searched. Default sweeps skip K2 scenes with
  a warning if KOTOR 2 is missing; selecting a K2 scene explicitly via `-Scenes` fails fast if KOTOR 2 is absent.
- Windows with a GPU that runs the engine headless. Nothing is compiled by the suite.

## Use

```powershell
# gate: the first two K1 scenes, classic against showcase; exit 0 means captures and traces are sound
.\modern\benchmark-suite.ps1 -Quick

# full sweep: every scene under classic, showcase and the A/B profiles that scene declares, then the report
.\modern\benchmark-suite.ps1

# one profile pair, one scene
.\modern\benchmark-suite.ps1 -Profiles classic,showcase -Scenes 02-dark-saber

# compare against a baseline and fail if any classic capture on a static scene drifts from it
.\modern\benchmark-suite.ps1 -Profiles classic,showcase -Scenes 12-k2-telos-citadel `
    -CompareWith .\modern\run\benchmark\<earlier-stamp> -CheckClassicZeroDiff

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

```text
# title: ...      heading in the report
# shows: ...      which features the scene is built to show
# look: ...       what to look at in the pictures
# game: k1        target install: k1 (default) or k2
# compare: showcase-nosss, showcase-nogi     the A/B profiles to run besides classic and showcase
```

| Script | Game | Module | Shows |
|---|---|---|---|
| `01-outdoor-sun-shadows` | K1 | `danm13` | a landed ship's long evening shadow over the paving, soft penumbra, a companion's contact shadow |
| `02-dark-saber` | K1 | `tar_m03aa` | a lit lightsaber as a colored point light in a dark corridor |
| `03-face-closeup` | K1 | `danm14aa` | face close-ups against the low sun: skin subsurface scattering |
| `04-surface-relief` | K1 | `danm13` | paving and wall panels at grazing angles: parallax and detail normals |
| `05-colour-bounce` | K1 | `tar_m02ae` | bounce light from the cantina's ceiling lamp, neon signs and glow strips |
| `06-foliage-alpha` | K1 | `danm14aa` | alpha-tested grass blades, brush, rocks and horizon trees under evening light + static flicker burst |
| `07-alpha-grates` | K1 | `tar_m05aa` | long perspective view across perforated metal sewer floor grating + static flicker burst |
| `08-particles-force` | K1 | `kas_m23aa` | waterfall mist particles, walkway lanterns, vines, lit green saber and Force cast + static flicker burst |
| `09-dark-interior` | K1 | `tar_m04aa` | dark stone ruins with ceiling vents and drifting smoke emitters + static flicker burst |
| `10-taris-daylight` | K1 | `tar_m02ad` | bright Taris Upper City North walkway, arched lights and wide daylight windows + static flicker burst |
| `11-crowded-cantina-lights` | K1 | `tat_m17ad` | Anchorhead Cantina patrons, skylight shafts, rotating fan cutout and overlapping point lights + static flicker burst |
| `12-k2-telos-citadel` | K2 | `201tel` | KOTOR 2 Telos Citadel Station perforated floor grating, ramp and upper vents + static flicker burst |

Scenes use a free camera, so the HUD is not drawn. Companions are spawned with `spawncreature p_bastilla 9001`,
selected with `selectobjectbyid` and placed with `setposition`. A lit lightsaber needs the `lightsabers <1|0>
[item_tpl]` console command: it equips the template in the right hand and powers it (wait a few frames after the
equip before powering). Modules that open with a conversation are skipped with `autoskipenable` plus
`autoskipentries` and `autoskipreplies`.

Static scenes such as `12-k2-telos-citadel` hold bit-identical `classic` output across runs (`meanDiff = 0` with
`-CheckClassicZeroDiff`). Scenes with time-driven world motion (wind-swaying grass in `06`, waterfall mist/vines in
`08`, smoke in `09`, rotating fan/NPCs in `11`, ambient ceiling critters in `07`) still support same-run `flicker`
checks, while cross-run `classic` diffs reflect elapsed wall-clock delta between runs.

## Flicker metric, baseline diff and frame budget

- **Flicker metric**: scenes `06`–`12` include five static-camera captures (`shots/flicker-01.tga`..`flicker-05.tga`,
  two frames apart). The suite measures average consecutive BT.709 luminance delta (`0`–`255`) across all pixels so
  aliasing shimmer and temporal anti-aliasing changes can be tracked over time.
- **Baseline image diff**: `-CompareWith <run-dir>` computes per-shot `meanDiff`, `maxDiff` and `changedPct` against
  the matching `(profile, scene, shot)` TGA in the baseline run, plus FPS and flicker deltas. Adding
  `-CheckClassicZeroDiff` fails the gate if any non-flicker `classic` capture drifts from the baseline.
- **Target frame budget**: 60 fps (`16.67 ms`) at 2560x1440 on an RTX 3060 / RX 6600-class GPU for the default preset.

Known limits: skinned character bodies cast no shadow map in this engine, so characters show only the small
shadows of their non-skinned parts and the contact-shadow term; the large cast shadows come from ships, walls and
props. If a module is patched and a framing moves, re-record it with `camera free`, `campos`, `camlook` and `camstatus`.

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
with fewer than 60 frames. With `-CompareWith` and `-CheckClassicZeroDiff`, any non-zero `classic` diff against the
baseline also fails the gate. FPS itself is machine-dependent, so it is reported but not gated.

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
