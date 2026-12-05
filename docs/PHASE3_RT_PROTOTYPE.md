# Phase 3.1: DXR dynamic-light shadow prototype

A ray-traced shadow pass for the dynamic point lights of the modern lighting path (lightsabers, blaster bolts,
runtime `DynamicLight`s), built to measure whether ray tracing earns a Vulkan port (Phase 3.2). It is opt-in, off by
default, Windows only, and leaves the classic and the default modern output unchanged. Baked lightmaps, area lights
and the sun keep their existing shadow paths; there is no RT global illumination, reflection or path tracing.

## Enable

- Command line: `--rt-shadows 1` (config key `rt_shadows=1` in `reone.cfg`). It needs `--pbr 1 --lighting 1`.
- In game: Modern panel, `RT Dynamic Shadows (DXR)`. The checkbox is disabled with the reason as tooltip when modern
  lighting is off or the backend cannot start (no D3D12, no DXR 1.1, adapter mismatch).
- Benchmark profile: `showcase-rt` in `modern\benchmark-suite.ps1` is `showcase-taa` plus `--rt-shadows 1`:

```powershell
.\modern\benchmark-suite.ps1 -Profiles showcase-taa,showcase-rt `
    -Scenes 02-dark-saber,09-dark-interior,11-crowded-cantina-lights,12-k2-telos-citadel -Width 1280 -Height 720
```

## Architecture

The renderer stays OpenGL. A D3D12 device on the same adapter runs one DXR 1.1 compute shader (inline `RayQuery`,
`cs_6_5`) and shares its textures and a fence with GL through `GL_EXT_memory_object_win32` /
`GL_EXT_semaphore_win32`, the same interop pattern as the DLAA pass (`src/libs/graphics/dlaa.cpp`).

| Part | Where | What it does |
|---|---|---|
| Options | `GraphicsOptions::rtShadows`, `--rt-shadows`, Modern panel | Default off; reset by the presets |
| Backend | `src/libs/graphics/rtshadows.cpp`, `include/reone/graphics/rtshadows.h` | Loads `d3d12.dll`/`dxgi.dll` at run time, matches the GL adapter by LUID, checks DXR tier 1.1, owns the BLAS/TLAS and the shared images |
| Shader | `src/libs/graphics/shaders/rtshadows.hlsl` (compiled into `rtshadows_cs.h`) | Reconstructs world position from depth, offsets along the normal, traces 2 rays per light to a small disk around the light, writes visibility per light |
| Inputs pass | `glsl/f_pbr_rtinputs.glsl` | Copies G-buffer depth (R32F) and eye-space normal (RGBA16F) into the shared images |
| Scene side | `collectRtShadowCasters()` in `src/libs/scene/graph.cpp`, `rtLightCandidates`, `selectRtShadowLights` | Builds the light list and the caster list for the frame |
| Pipeline | `PBRRenderPipeline::applyRtShadows()` | Runs after the G-buffer, velocity, SSAO/SSR and SSGI passes, before `combineOpaqueGeometry` |
| Combine | `glsl/f_pbr_combine.glsl` | Multiplies each selected light's radiance by its mask channel and skips the screen-space contact shadow for that light |

**Mask.** One RGBA8 texture at render resolution; channel `i` holds the visibility (0..1) of selected light `i`.
`uRTShadowLightIndices` maps the channels to the combine shader's light indices; `-1` marks an unused channel. When
the pass does not run, the combine shader treats visibility as 1.

**Light selection.** Up to `kMaxRtShadowLights = 4` lights per frame from the lights the frame already sends to the
shader. Only dynamic point lights qualify (not ambient-only, not directional, positive radius and multiplier).
They are ranked by `multiplier * radius / max(1, distance to camera)`, ties by light index.

**Casters.** Opaque meshes of room, door, creature and placeable models that are in the frame's draw list. Saber
blades and empty meshes are skipped. Static meshes reference their `Mesh` and world transform; skinned meshes are
skinned on the CPU every frame (`MeshSceneNode::skinnedPositions()`) and uploaded as dynamic geometry.

**Acceleration structures.** Static BLAS are built once and cached, keyed by mesh pointer, vertex/face counts and
`Mesh::generation()`; the cache is dropped on area load (`RtShadows::invalidateScene()`) and when it exceeds
`kMaxStaticBlasCache = 2048` entries. Dynamic BLAS are rebuilt per frame in per-slot buffers; the TLAS is rebuilt
every frame. Ray bias: normal offset 0.04, `TMin` 0.02, `TMax` = distance to the light sample minus 0.14.

**Fail-safe.** Any initialization or runtime failure (missing DLL, no DXR 1.1, adapter mismatch, allocation or
mapping failure, a failed queue wait or signal, a shared-fence wait that times out after 5 s, device removal) disables
RT shadows for the session with one warning; rendering continues without the mask. `d3d12.dll` and `dxgi.dll` are
loaded from System32 only. The Modern panel starts the backend only when the box is ticked.

## Measurements

RTX 5070 Ti, Windows, `showcase-taa` against `showcase-rt`, both resolutions, one run each, plus a repeat of both
profiles at 1280x720 for run-to-run variation. Every run exited 0, every capture was non-black, every RT run logged
`RT shadows: D3D12 DXR 1.1 bridge ready` and no RT warning, and there was no device removal.

Frame times are steady state: frames 36 to the end of the trace, which leaves out the area load (frame 29) and the
first frame after it (frame 30). The suite's own `1 % low` includes those two frames and the capture stalls, so it
mostly measures loading; it is listed in the second table. 1 % low below is the mean of the slowest 1 % of the
steady-state frames.

### Steady-state frame time

| Scene | Res | TAA avg ms | RT avg ms | Delta ms | TAA FPS | RT FPS | TAA p95 | RT p95 | TAA 1 % low | RT 1 % low |
|---|---|---|---|---|---|---|---|---|---|---|
| 02-dark-saber | 720p | 1.62 / 1.55 | 2.48 / 2.40 | +0.86 / +0.85 | 618 / 644 | 403 / 417 | 2.04 / 1.73 | 2.86 / 2.64 | 3.67 / 3.55 | 6.37 / 5.69 |
| 09-dark-interior | 720p | 2.20 / 2.00 | 2.69 / 2.49 | +0.49 / +0.49 | 454 / 500 | 372 / 401 | 3.09 / 2.61 | 3.69 / 2.89 | 4.23 / 4.49 | 10.39 / 7.96 |
| 11-crowded-cantina-lights | 720p | 1.68 / 1.59 | 2.27 / 2.25 | +0.59 / +0.66 | 596 / 627 | 440 / 444 | 2.08 / 1.73 | 2.62 / 2.47 | 4.88 / 4.56 | 6.27 / 5.63 |
| 12-k2-telos-citadel | 720p | 1.65 / 1.51 | 2.49 / 2.58 | +0.84 / +1.07 | 604 / 661 | 402 / 388 | 2.29 / 1.69 | 2.88 / 3.21 | 9.43 / 6.44 | 8.02 / 8.14 |
| 02-dark-saber | 1440p | 4.58 | 6.79 | +2.21 | 218 | 147 | 5.02 | 7.86 | 9.45 | 13.21 |
| 09-dark-interior | 1440p | 4.43 | 5.41 | +0.98 | 226 | 185 | 5.03 | 6.65 | 13.81 | 16.45 |
| 11-crowded-cantina-lights | 1440p | 4.58 | 5.35 | +0.77 | 218 | 187 | 4.99 | 5.97 | 15.26 | 16.16 |
| 12-k2-telos-citadel | 1440p | 4.32 | 6.60 | +2.28 | 232 | 152 | 5.07 | 8.13 | 14.92 | 20.20 |

720p cells are `run 1 / run 2`. Between the two 720p runs the same profile moved by up to 0.2 ms average; 1 % low
moved by up to 3 ms between runs, so treat it as indicative only.

### Suite numbers (whole trace) and loading

| Scene | Res | TAA avg / p95 / 1 % low ms | RT avg / p95 / 1 % low ms | Load frames 29+30, TAA / RT ms |
|---|---|---|---|---|
| 02-dark-saber | 720p | 2.10 / 2.06 / 51.2 | 3.36 / 2.91 / 92.2 | 371 / 746 |
| 09-dark-interior | 720p | 2.93 / 3.15 / 77.8 | 3.58 / 3.79 / 100.2 | 556 / 704 |
| 11-crowded-cantina-lights | 720p | 2.11 / 2.14 / 47.2 | 2.99 / 2.66 / 78.2 | 285 / 540 |
| 12-k2-telos-citadel | 720p | 3.16 / 2.31 / 154.7 | 3.43 / 2.93 / 101.8 | 1151 / 740 |
| 02-dark-saber | 1440p | 4.99 / 5.04 / 58.4 | 7.50 / 7.90 / 95.5 | 393 / 722 |
| 09-dark-interior | 1440p | 4.90 / 5.12 / 66.3 | 6.26 / 6.67 / 108.9 | 420 / 750 |
| 11-crowded-cantina-lights | 1440p | 4.85 / 5.05 / 45.0 | 6.04 / 6.04 / 90.0 | 237 / 605 |
| 12-k2-telos-citadel | 1440p | 4.83 / 5.11 / 68.9 | 7.43 / 8.14 / 112.2 | 441 / 773 |

The first frame after an area load costs about 170 to 230 ms more with RT on (frame 30: TAA 3 to 25 ms, RT 171 to
235 ms across all runs). That frame builds every static BLAS of the visible area at once (178 to 321 builds, see
below). Later BLAS builds show up as smaller spikes: in 09-dark-interior the camera move at RT frames 85 and 94 built
53 and 48 new BLAS, which match the 18 ms and 14 ms frames at trace frames 115 and 124.

### Casters and BLAS cache

Logged with temporary per-frame instrumentation (removed again; the measured builds above are clean):

| Scene | Lights traced | Static casters (max) | Dynamic casters (max) | Static BLAS cached (max) | BLAS built on first frame |
|---|---|---|---|---|---|
| 02-dark-saber | 4 | 194 | 31 | 202 | 178 |
| 09-dark-interior | 4 | 322 | 17 | 328 | 226 |
| 11-crowded-cantina-lights | 4 | 333 | 48 | 323 | 321 |
| 12-k2-telos-citadel | 4 | 319 | 31 | 312 | 282 |

The largest cache (328) stays far below `kMaxStaticBlasCache = 2048`, so the cache-flush path is not reached in
these scenes.

### Image difference

`changed` is the share of pixels whose largest channel differs by more than 1 between two captures (the suite's
`KotorTgaMetrics::GetDiff`); `mean` is the mean absolute channel difference (0..255). The scenes are not
deterministic (particles, idle animations, an animated rubble mesh in 09), so the same profile run twice is the
noise floor.

| Scene / shot | TAA vs RT 720p | TAA vs RT 1440p | TAA vs TAA (noise) 720p | RT vs RT (noise) 720p |
|---|---|---|---|---|
| 02 a-corridor | 5.63 % (mean 0.163) | 5.27 % (0.163) | 0.99 % (0.046) | 1.81 % (0.080) |
| 02 b-side | 21.64 % (1.651) | 20.72 % (1.695) | 7.05 % (1.245) | 7.77 % (1.334) |
| 02 c-low | 7.36 % (0.159) | 6.65 % (0.165) | 1.04 % (0.053) | 1.57 % (0.070) |
| 09 a-smoke-rubble | 2.62 % (0.185) | 3.19 % (0.226) | 2.43 % (0.159) | 2.59 % (0.193) |
| 09 b-undercity-vents | 2.29 % (0.155) | 3.38 % (0.228) | 2.70 % (0.193) | 2.22 % (0.146) |
| 09 c-low-fog | 10.74 % (1.918) | 12.44 % (1.872) | 9.13 % (0.594) | 11.56 % (1.960) |
| 11 a-cantina-floor | 3.31 % (0.119) | 6.47 % (0.592) | 2.16 % (0.085) | 3.13 % (0.113) |
| 11 b-bar-skylights | 3.63 % (0.121) | 10.47 % (1.363) | 2.47 % (0.094) | 3.07 % (0.111) |
| 11 c-patrons-table | 4.09 % (0.128) | 5.55 % (0.620) | 3.03 % (0.105) | 3.30 % (0.109) |
| 12 a-grate-ramp | 1.94 % (0.121) | 3.53 % (0.190) | 0.94 % (0.053) | 1.10 % (0.066) |
| 12 b-low-grate | 2.44 % (0.135) | 2.69 % (0.143) | 1.57 % (0.081) | 1.26 % (0.072) |
| 12 c-balcony-vents | 3.38 % (0.149) | 2.61 % (0.138) | 2.70 % (0.096) | 1.23 % (0.073) |

Only 02-dark-saber is clearly above the noise floor (about 5 to 7 % against 1 to 2 % on a-corridor and c-low;
b-side's larger figure is mostly smoke). In 09, 11
and 12 the TAA-versus-RT difference is within or close to the run-to-run difference; amplified difference images
show it comes from smoke, grass, an animated rubble mesh and creature idle poses (the 1440p cantina figure is
creature poses), not from shadows.

## Visual findings

Checked by reading every capture of both profiles and amplified per-pixel difference images.

- **No failures.** No black frames, no missing geometry, no shadow acne or striping on walls, floors or characters,
  no wrongly oriented shadows. The mask uses the same orientation as the G-buffer.
- **02-dark-saber.** The visible change: the saber wielder and the two companions get darker flanks on the side
  turned away from the blade, and the blade light is blocked by the bodies and the corridor geometry (faint darkening
  on the far wall and around the arch). At normal viewing it is subtle; side by side the RT and non-RT captures are
  hard to tell apart without the difference image.
- **Ceiling-arch seams.** The thin seams seen along ceiling-arch creases in the raw mask during development are not
  visible in the final colour image (checked at 1440p with 3x brightness); bias and `TMin` were left unchanged.
- **09-dark-interior, 11-crowded-cantina-lights, 12-k2-telos-citadel.** No RT effect that can be seen in the final
  image. Their selected dynamic lights are weak or far from occluders, and baked lightmaps already carry the shadows.
  12 shows a faint extra darkening on the ceiling above the docked ship.
- The large black area on the cantina floor in `11 b-bar-skylights` is present without RT as well; it is not part
  of this work.

## Known limits

- Models culled from the frame's draw list cast no RT shadow, so off-screen occluders are missing.
- Dangly meshes are traced in their rest pose.
- 2 rays per light per pixel with a temporal rotation leave speckle in penumbrae that TAA has to hide.
- At most 4 lights per frame; further dynamic lights keep the screen-space contact shadow.
- A CPU wait on the shared fence gives up after 5 s and turns RT shadows off; a GPU hang that long is already a
  driver reset (TDR) on Windows, so the frames before it are not recovered.
- Windows with D3D12 DXR tier 1.1 on the same adapter as the GL context only; tested on NVIDIA only.
- Skinned meshes are skinned on the CPU every frame and their BLAS rebuilt; that cost grows with creature count.
- The first frame after an area load stalls about 170 to 235 ms while the static BLAS are built.
- Frame times are whole-frame wall time from `--frametrace` in headless runs; the RT cost is not split into CPU
  (skinning, BLAS/TLAS build, fence wait) and GPU (trace) time.
- 1440p is a single run with no repeat, so it has no noise floor of its own; that matters most for the
  11-crowded-cantina-lights 1440p pixel diffs, which are attributed to creature poses without a 1440p reference.

## Recommendation for Phase 3.2 (Vulkan port)

**Not yet; no-go on this evidence.** The prototype works and is stable, but what it buys is small:

- Visible gain: only the lightsaber scene shows a difference above the run-to-run noise, and even there it is a
  subtle darkening on character flanks and nearby walls. The other three scenes look the same with RT on.
- Cost: +0.5 to +1.1 ms per frame at 720p and +0.8 to +2.3 ms at 1440p (17 to 53 % more frame time than
  `showcase-taa` at 1440p), plus a one-off 170 to 235 ms stall on every area entry.

A Vulkan port would make this vendor-neutral and remove the interop and fence overhead, but it would not change what
the shadows add to KOTOR's lightmapped scenes. Reconsider the port if a later feature shows a gain clearly above the
noise floor (for example RT reflections on the reflective materials in Phase 3.3, or DLSS frame generation, which
needs an engine-owned swap chain), and decide then on those measurements.
