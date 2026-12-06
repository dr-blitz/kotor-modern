# Phase 3.3: DXR 1.1 selective ray-traced reflections prototype

A selective ray-traced reflection pass for glossy and metallic surfaces in the modern lighting path, built on the Phase 3.1 DXR 1.1 bridge (`RtShadows`) to measure whether off-screen ray-traced reflections justify the Phase 3.2 Vulkan port. It is opt-in, off by default, Windows DXR 1.1 only, and leaves classic mode (`--lighting 0 --pbr 0`) and default modern output untouched.

## Enable

- Command line / config: `--rt-reflections 1` (config key `rt_reflections=1` in `reone.cfg`), default `false` and reset to `false` by quality presets (Low/Medium/High). Requires `--pbr 1 --lighting 1`.
- In game: Modern panel, `RT Reflections (DXR)`. Shares the lazy `RtShadows::instance().available()` guard with `RT Dynamic Shadows (DXR)`; when modern lighting is off or the D3D12/DXR 1.1 backend cannot start, the checkbox is disabled with the failure reason as tooltip.
- Benchmark profiles in `modern\benchmark-suite.ps1`: `showcase-ssr` (`--ssr 1`), `showcase-rt-reflect` (`--rt-reflections 1`), and `showcase-rt-both` (`--rt-shadows 1 --rt-reflections 1`), compared against `showcase-taa` (all based on `showcase` with `--fxaa 0 --taa 1 --auto-exposure 1`):

```powershell
.\modern\benchmark-suite.ps1 -Profiles showcase-taa,showcase-ssr,showcase-rt-reflect,showcase-rt-both `
    -Scenes 02-dark-saber,05-colour-bounce,11-crowded-cantina-lights,12-k2-telos-citadel -Width 2560 -Height 1440
```

## Architecture

The pass reuses the Phase 3.1 DXR 1.1 bridge (`RtShadows` in `src/libs/graphics/rtshadows.cpp`, `include/reone/graphics/rtshadows.h`) with **no duplicate D3D12 device, static BLAS cache, per-frame TLAS build, or GL<->D3D12 interop fence**. `RtShadows::evaluateFrame()` builds the TLAS once per frame and dispatches `rtshadows.hlsl` (`u0`, RGBA8) and/or `rtreflections.hlsl` (`u1`, RGBA16F) before `combineOpaqueGeometry`.

| Part | Where | What it does |
|---|---|---|
| Options & UI | `GraphicsOptions::rtReflections`, `--rt-reflections` / `rt_reflections`, `ModernPanel` | Default `false`, reset by presets; `RT Reflections (DXR)` toggle gated by `RtShadows::instance().available()` |
| Bridge extension | `src/libs/graphics/rtshadows.cpp`, `include/reone/graphics/rtshadows.h` | Adds `RtReflectionParams`, `RtEvaluateResult`, `RtInstanceMaterial`, `litHistoryIn` (`RGBA16F`), and `reflectOut` (`RGBA16F`, `u1`) to `RtShadows`; `evaluateFrame()` shares one TLAS build and fence sync |
| Compute shader | `src/libs/graphics/shaders/rtreflections.hlsl` (`cs_6_5`, compiled into `src/libs/graphics/rtreflections_cs.h`) | Traces 1 inline `RayQuery` reflection ray per qualifying pixel; shades hits from `litHistoryIn` or per-instance `RtInstanceMaterial` |
| History & inputs | `glsl/f_pbr_rthistory.glsl`, `glsl/f_pbr_rtinputs.glsl`, `PBRRenderPipeline` | Captures previous-frame lit opaque color + view distance into `cbRtLitHistory` (reset on `invalidateHistory()` and `isCameraCut`) and copies depth, eye-space normal, and history into shared GL/D3D12 images |
| Scene materials | `collectRtShadowCasters()` in `src/libs/scene/graph.cpp` | Populates `RtStaticMeshRef` / `RtDynamicMeshData` `baseColor` (`triMesh->diffuse * 0.45`) and `emissive` (`MeshSceneNode::selfIllumColor()`) |
| Combine | `glsl/f_pbr_combine.glsl` (`#ifdef R_LIGHTING_MODERN` only) | Samples `sRTReflections` (`TextureUnits::rtReflections = 27`) and blends into `environment` when `uRTReflectionsEnabled > 0.5`; zero change to Classic mode |

**Selective ray dispatch.** `rtreflections.hlsl` early-outs (writing transparent black) when `depth >= 1.0`, `roughness <= 0.001`, or `roughness > 0.55` (`cameraPos.w = 0.55f`), and when the reflected vector points below the surface normal (`dot(R, worldN) <= 0.0`). Qualifying pixels trace 1 inline `RayQuery<RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES>` closest-hit ray (`origin = worldPos + worldN * 0.03`, `TMin = 0.02`, `TMax = 80.0`) with interleaved gradient noise (IGN) temporal cone jitter scaled by `roughness^2 * 0.25`.

**Hit shading & lit history.** Screen-visible hits are shaded from the previous frame's `cbRtLitHistory` (`glsl/f_pbr_rthistory.glsl` -> `litHistoryIn`, clamped to `8.0` per channel) after reprojecting `hitPos` with `prevViewProj` and validating against the stored view-space distance (`abs(hist.a - prevDist) <= max(0.45, 0.10 * prevDist)`). Off-screen, occluded, or first-frame hits (and any frame after `invalidateHistory()` or `isCameraCut`) fall back to per-instance `RtInstanceMaterial` indexed by `q.CommittedInstanceID()` (`baseColor * max(worldAmbient, 0.15) + emissive`). Output confidence is attenuated by distance (`60..80`) and roughness (`0.12..0.55`), then composited in `glsl/f_pbr_combine.glsl` via `mix(environment, rtRefl.rgb, clamp(rtWeight, 0.0, 1.0))` (for non-envmapped surfaces, weighted further by `(1.0 - smoothstep(0.15, 0.50, roughness)) * 0.85`).

## Measurements

RTX 5070 Ti, Windows, single run per profile/scene at both `1280x720` and `2560x1440` across `showcase-taa`, `showcase-ssr`, `showcase-rt-reflect`, and `showcase-rt-both`. All 32 runs exited 0 (`Ok: true`), all 16 RT runs logged `RT shadows: D3D12 DXR 1.1 bridge ready`, and there were zero `RT shadows are off:` warnings, errors, or TDRs.

`avgMs`, `fps`, `p95Ms`, `p99Ms`, and `1% low FPS` below come directly from `summary.json` across the full `--frametrace` run (including area-load static BLAS build spikes in `1% low FPS`; whole-frame wall time with no CPU/GPU split).

### 720p (`1280x720`)

| Scene | Profile | Frames | Avg ms | FPS | P95 ms | P99 ms | 1% low FPS | Flicker |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 02-dark-saber | `showcase-taa` | 842 | 2.337 | 428.0 | 1.607 | 4.487 | 9.6 | — |
| 02-dark-saber | `showcase-ssr` | 842 | 1.963 | 509.5 | 1.578 | 4.524 | 14.6 | — |
| 02-dark-saber | `showcase-rt-reflect` | 842 | 3.250 | 307.7 | 2.471 | 6.673 | 7.3 | — |
| 02-dark-saber | `showcase-rt-both` | 842 | 2.963 | 337.5 | 2.612 | 9.531 | 10.9 | — |
| 05-colour-bounce | `showcase-taa` | 752 | 3.053 | 327.5 | 3.621 | 7.263 | 11.2 | — |
| 05-colour-bounce | `showcase-ssr` | 752 | 2.805 | 356.5 | 2.998 | 7.458 | 14.1 | — |
| 05-colour-bounce | `showcase-rt-reflect` | 752 | 4.268 | 234.3 | 5.074 | 12.102 | 8.1 | — |
| 05-colour-bounce | `showcase-rt-both` | 752 | 3.950 | 253.2 | 3.939 | 15.132 | 8.3 | — |
| 11-crowded-cantina-lights | `showcase-taa` | 765 | 1.656 | 603.8 | 1.517 | 15.983 | 19.2 | 1.3484 |
| 11-crowded-cantina-lights | `showcase-ssr` | 765 | 1.544 | 647.6 | 1.576 | 7.495 | 25.6 | 1.3468 |
| 11-crowded-cantina-lights | `showcase-rt-reflect` | 765 | 3.056 | 327.2 | 3.623 | 11.087 | 10.9 | 1.3508 |
| 11-crowded-cantina-lights | `showcase-rt-both` | 765 | 2.706 | 369.5 | 2.579 | 10.837 | 12.2 | 1.3491 |
| 12-k2-telos-citadel | `showcase-taa` | 765 | 2.480 | 403.2 | 1.889 | 5.167 | 9.3 | 0.2159 |
| 12-k2-telos-citadel | `showcase-ssr` | 765 | 2.099 | 476.4 | 2.008 | 4.758 | 14.9 | 0.2160 |
| 12-k2-telos-citadel | `showcase-rt-reflect` | 765 | 3.713 | 269.3 | 3.987 | 8.165 | 8.7 | 0.2160 |
| 12-k2-telos-citadel | `showcase-rt-both` | 765 | 3.596 | 278.1 | 4.105 | 8.309 | 9.1 | 0.2159 |

### 1440p (`2560x1440`)

| Scene | Profile | Frames | Avg ms | FPS | P95 ms | P99 ms | 1% low FPS | Flicker |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 02-dark-saber | `showcase-taa` | 842 | 4.705 | 212.5 | 5.502 | 14.703 | 15.1 | — |
| 02-dark-saber | `showcase-ssr` | 842 | 4.784 | 209.0 | 5.569 | 14.694 | 15.2 | — |
| 02-dark-saber | `showcase-rt-reflect` | 842 | 5.856 | 170.8 | 6.293 | 18.055 | 9.8 | — |
| 02-dark-saber | `showcase-rt-both` | 842 | 7.187 | 139.1 | 7.698 | 21.528 | 9.5 | — |
| 05-colour-bounce | `showcase-taa` | 752 | 4.568 | 218.9 | 5.027 | 19.383 | 12.3 | — |
| 05-colour-bounce | `showcase-ssr` | 752 | 4.799 | 208.4 | 5.179 | 20.067 | 12.3 | — |
| 05-colour-bounce | `showcase-rt-reflect` | 752 | 5.854 | 170.8 | 5.804 | 23.405 | 7.7 | — |
| 05-colour-bounce | `showcase-rt-both` | 752 | 6.185 | 161.7 | 6.490 | 22.145 | 7.7 | — |
| 11-crowded-cantina-lights | `showcase-taa` | 765 | 4.308 | 232.1 | 5.723 | 20.907 | 19.4 | 1.4320 |
| 11-crowded-cantina-lights | `showcase-ssr` | 765 | 4.463 | 224.0 | 5.353 | 21.308 | 20.2 | 1.4241 |
| 11-crowded-cantina-lights | `showcase-rt-reflect` | 765 | 5.681 | 176.0 | 6.199 | 22.523 | 10.7 | 1.4729 |
| 11-crowded-cantina-lights | `showcase-rt-both` | 765 | 5.782 | 172.9 | 6.209 | 21.376 | 10.6 | 1.4974 |
| 12-k2-telos-citadel | `showcase-taa` | 765 | 4.285 | 233.4 | 5.101 | 16.764 | 13.4 | 0.1497 |
| 12-k2-telos-citadel | `showcase-ssr` | 765 | 4.485 | 223.0 | 5.163 | 18.573 | 13.5 | 0.1497 |
| 12-k2-telos-citadel | `showcase-rt-reflect` | 765 | 5.563 | 179.8 | 5.785 | 18.150 | 8.7 | 0.1498 |
| 12-k2-telos-citadel | `showcase-rt-both` | 765 | 7.150 | 139.9 | 7.446 | 23.273 | 8.3 | 0.1498 |

At 1440p, `showcase-rt-reflect` adds `+1.15 ms` to `+1.37 ms` over `showcase-taa` (`5.56–5.86 ms` vs `4.29–4.71 ms`). Running both shadows and reflections (`showcase-rt-both`) adds `+1.47 ms` to `+2.87 ms` over `showcase-taa` (`5.78–7.19 ms` vs `4.29–4.71 ms`).

### Image difference (1440p)

Sampled-pixel diffs at `2560x1440` against `showcase-taa` (`mean` = mean absolute channel delta `0..255`; `chg>=3` = share of pixels with max channel delta >= 3):

- Static architectural scenes show small overall differences:
  - `05-colour-bounce/a-hall`: `showcase-rt-reflect` mean `0.48`, `chg>=3` `4.87%` (vs `showcase-ssr` mean `0.34`).
  - `12-k2-telos-citadel/a-grate-ramp`: `showcase-rt-reflect` mean `0.27`, `chg>=3` `0.28%` (vs `showcase-ssr` mean `0.29`).
- Scenes with moving NPCs and glossy accents show larger local differences, partly reflecting non-screen-space rays combined with animation frame differences:
  - `11-crowded-cantina-lights/b-bar-skylights`: `showcase-rt-reflect` mean `1.58`, max `153`, `chg>=3` `5.65%` (vs `showcase-ssr` mean `0.42`).
  - `02-dark-saber/b-side`: `showcase-rt-reflect` mean `1.75`, max `137`, `chg>=3` `6.49%` (vs `showcase-ssr` mean `1.67`).

## Visual findings

- **No failures.** All 96 captures across 720p and 1440p rendered cleanly with no black frames, missing geometry, or device removals.
- **Subtle vanilla impact.** Most vanilla KOTOR level textures have no envmap tag, so `guessMaterial()` (`glsl/i_material.glsl`) assigns high roughness (`0.75–0.90`), which lies above the `0.55` selective cutoff (`cameraPos.w = 0.55f`). As a result, vanilla RT reflection gains remain subtle over modern IBL/SSR unless paired with explicit `modern/materials.json` entries or mod PBR overrides (`roughness <= 0.55`, such as `202tel_flr01` / `lda_flr01` / droid and console materials).

## Known limits

- Surfaces with `roughness > 0.55` or `roughness <= 0.001` are skipped by the selective cutoff, so rough architectural stone/plaster/terrain receives no RT reflection contribution.
- 1 ray per qualifying pixel with IGN cone jitter relies on TAA and `roughFade` to smooth noisy glossy reflections.
- Screen-visible hits reuse 1-frame-old `cbRtLitHistory`; off-screen, occluded, or first-frame hits fall back to coarse `RtInstanceMaterial` (`baseColor * max(worldAmbient, 0.15) + emissive`) without dynamic light evaluation or textures.
- Shares Phase 3.1's scene-collection and bridge limits: draw-list-culled geometry is absent from the TLAS, dangly meshes are traced in rest pose, skinned meshes rebuild dynamic BLAS on CPU every frame, area entry incurs static BLAS build spikes (reflected in whole-trace `1% low FPS`), and Windows DXR 1.1 on the same adapter as GL is required.
- Trace timings are whole-frame wall time across the full trace (`summary.json`) without a CPU/GPU split.

## Recommendation for Phase 3.2 (Vulkan port)

Selective RT reflections alone on vanilla assets add `+1.2–1.4 ms` at 1440p (plus BLAS build overhead) for modest visual change over modern IBL/SSR unless `materials.json` lowers roughness on key surfaces. Still, establishing a clean Vulkan RHI foundation (`feat/phase3-vulkan-foundation`, Track 4) remains worthwhile long-term to eliminate GL<->D3D12 interop/sync overhead, enable cross-vendor RT, and unlock Phase 4 engine-owned swapchain features (Frame Generation / Ray Reconstruction).
