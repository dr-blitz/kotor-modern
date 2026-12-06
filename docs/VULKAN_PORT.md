# Phase 3.2: Vulkan foundation and port assessment

The first step of Phase 3.2. It adds a renderer option and a Vulkan hardware probe, and keeps rendering on OpenGL.
There is no Vulkan renderer: asking for one logs what the machine offers and then runs the OpenGL renderer as
before. This document records what the probe adds, what it measured here, what a real port would take in this
codebase, and whether that port is worth doing now.

## Enable

- Command line: `--renderer vulkan` (also `vk` or `1`); `--renderer opengl` (`gl`, `0`) is the default. Other values
  stop with `--renderer must be opengl or vulkan`.
- Config key: `renderer=vulkan` in `reone.cfg`; the options menu writes the current value back.
- Without `--renderer vulkan` nothing changes: no probe runs and `vulkan-1.dll` is never loaded.

## What the probe does

`probeVulkan()` (`src/libs/graphics/vulkanprobe.cpp`, `include/reone/graphics/vulkanprobe.h`) needs no Vulkan SDK
and no headers. It loads the loader at run time (`vulkan-1.dll` from System32 on Windows, `libvulkan.so.1`
elsewhere, `libvulkan.so` as a second try), declares the few Vulkan structs it uses itself, and then:

1. creates a Vulkan 1.1 instance with no layers or extensions;
2. lists the physical devices, their properties, queue families and device extensions;
3. picks one device with both a graphics and a compute queue, preferring discrete over integrated over virtual
   GPUs, then devices offering ray query, acceleration structures and Win32 external memory;
4. creates a logical device with one graphics queue and one compute queue (a dedicated compute family when there
   is one), then destroys it, destroys the instance and unloads the loader.

It reports the device name and type, the API version, the device count, the graphics and compute queue families,
whether `VK_KHR_ray_query`, `VK_KHR_acceleration_structure` and `VK_KHR_external_memory_win32` are offered, and
whether device creation worked. Every failure (no loader, missing entry point, instance or device creation error,
no suitable device) ends with a one-line reason instead of an exception. The engine runs the probe once at start-up
in its own `try`, logs the summary, then logs that it is falling back to OpenGL. A probe that throws is logged as a
warning and the engine still starts on OpenGL.

## Measured on this machine

RTX 5070 Ti, Windows, K1 Steam install, `tar_m03aa` at 1280x720 headless, one captured frame per run, each run in
its own scratch working directory:

| Run | Exit | Probe and fallback lines in `engine.log` | `vulkan-1.dll` in process | Frame |
|---|---|---|---|---|
| `--renderer vulkan` | 0 | probe summary at 0.238 s, fallback warning | during the probe only (seen before 1 s, not after) | normal |
| `--renderer opengl` | 0 | none | never seen | normal |
| no `--renderer` | 0 | none | never seen | normal |

The probe line:

```text
Vulkan probe: NVIDIA GeForce RTX 5070 Ti (discrete, Vulkan 1.4.357, devices=2, gfx=0, cmp=2, rayQuery=yes,
accelStruct=yes, extMemWin32=yes, device=ok)
```

No run logged an `ERROR` line or wrote to stderr. The three frames show the same corridor, party and HUD; the
Vulkan run caught an extra "Item(s) Received" pop-up from the level script, a timing difference rather than a
rendering one. The frames are not bit-identical between runs, as expected from a live module with moving
creatures. `vulkan-1.dll` presence was sampled every 50 ms from outside the process, so a load shorter than that
would be missed.

## What a Vulkan renderer would have to replace

The OpenGL dependence is concentrated but deep. Counts are from the current tree.

| Layer | Where | OpenGL today | Vulkan work |
|---|---|---|---|
| Window and swap | `src/libs/graphics/window.cpp` | `SDL_WINDOW_OPENGL`, GL 4.0 core context, `SDL_GL_SwapWindow`, swap interval for vsync | `SDL_WINDOW_VULKAN`, surface, swap chain with recreate on resize, present modes for vsync, frame pacing |
| State and draw API | `Context` (`context.cpp` 559 lines, `context.h` 257) behind `IContext` | immediate GL calls, state stacks (viewport, depth, cull, blend, polygon, scissor), texture unit cache | command buffers, pipeline objects keyed by that state, render passes or dynamic rendering, per-frame synchronisation |
| Resources | `texture.cpp`, `framebuffer.cpp`, `renderbuffer.cpp`, `mesh.cpp`, `uniformbuffer.cpp`, `shader*.cpp` | GL object names (`nameGL()`), GL upload and mipmap calls | memory allocation, staging uploads, image layouts and barriers, descriptor sets |
| Raw GL calls | 10 files in `src/libs/graphics`, plus a comment-only mention in `scene/render/pipeline/retro.cpp` | 259 lines with `gl*` calls | all rewritten |
| Shaders | `glsl/` (95 snippets, 4083 lines) assembled by `src/libs/resource/provider/shaders.cpp` with defines | `#version 400 core`, 9 `std140` blocks, 104 sampler declarations (28 distinct) and 23 loose uniforms set by name | SPIR-V compile step, explicit `set`/`binding` on every resource, loose uniforms moved into blocks or push constants, Y-flip and depth-range handling |
| Render pipelines | `scene/render/pipeline/pbr.cpp` (1012 lines), `retro.cpp` (310 lines) | GBuffer, SSAO, SSR, SSGI, TAA, OIT, bloom passes through `IContext` | mostly reusable if `IContext` survives; every pass needs barriers between writes and reads |
| DLAA | `src/libs/graphics/dlaa.cpp` (709 lines) | D3D12 device sharing images with GL (`GL_EXT_memory_object_win32`) | becomes a native Vulkan path (Streamline or NGX on Vulkan); the interop code goes away |
| RT shadows | `src/libs/graphics/rtshadows.cpp` (1221 lines) + `rtshadows.hlsl` | D3D12 DXR 1.1 bridge over GL interop | rewrite as `VK_KHR_ray_query` compute with Vulkan acceleration structures; the HLSL can be compiled to SPIR-V |
| Debug UI | `src/apps/engine/engine.cpp` | `imgui_impl_opengl3` | `imgui_impl_vulkan` (already in `extern/dearimgui/backends`) with its own render pass and descriptor pool |
| Screen capture | `Context::captureScreen` | `glReadPixels` | copy swap chain or render target image to a host buffer; benchmarks and the classic zero-diff gate depend on it |

Two properties of the codebase help. Almost all scene code reaches the GPU through `IContext` and the resource
classes (59 source files under `src/libs` call into a context; only `pbr.cpp` touches a raw GL name, for the
RT shadow texture). And the probe already proves the loader, a discrete device, ray query and acceleration
structures are present on the target machine.

Two make it expensive. `IContext` is shaped around GL's bind-and-draw state machine, so a Vulkan backend has to
either emulate it (pipeline cache keyed by the pushed state, per-draw descriptor writes) or change the interface the
pipelines use. And the classic path must stay bit-identical: a second backend has to match GL's rasterisation,
filtering and blending closely enough to pass the classic zero-diff gate, or be held to a looser gate.

## Staged plan if the port goes ahead

Sizes are rough estimates of new or rewritten lines, not measurements.

| Stage | Content | Rough size | Exit check |
|---|---|---|---|
| 1 | Vulkan device, surface and swap chain owned by `Window`; clear and present only; `--renderer vulkan` still falls back for drawing | 800 to 1200 | window presents a cleared frame; resize and vsync work |
| 2 | Shader build step to SPIR-V with explicit bindings; loose uniforms moved into blocks; GL path keeps working from the same sources | 1000 to 1500 | GL classic zero-diff still 0; every program compiles to SPIR-V |
| 3 | Vulkan `Context` and resource classes behind the existing interfaces; retro pipeline and GUI | 3000 to 5000 | classic profile renders all benchmark scenes; diff against GL measured |
| 4 | PBR pipeline passes, barriers, TAA history, OIT | 2000 to 3000 | modern profiles render; frame times compared with GL |
| 5 | ImGui Vulkan backend, screen capture, benchmarks and tests | 500 to 800 | benchmark suite and headless captures work on Vulkan |
| 6 | Native RT shadows (ray query) and DLAA or Streamline on Vulkan; drop the D3D12 interop for this backend | 1500 to 2500 | RT and DLAA match the D3D12 bridge results |

Total: roughly 9,000 to 14,000 lines and a second backend to maintain next to OpenGL. Stages 1 and 2 are useful on
their own only if the port continues; stage 2 is the one most likely to disturb the existing GL output.

## Known limits

- The probe checks extension names only. It does not query feature structs (for example
  `rayQuery` in `VkPhysicalDeviceRayQueryFeaturesKHR`) and does not enable any extension on the test device.
- Only this machine (one NVIDIA GPU) was probed. AMD, Intel and non-Windows loaders are untested; the Linux branch
  compiles the `libvulkan.so.1` path but was not run.
- `devices=2` is the loader's count; which second device it reports (another adapter or a software device) was not
  checked.
- The fallback is unconditional: a successful probe still renders with OpenGL.

## Recommendation

**Keep the probe; do not start the port yet.** The probe is small, opt-in and costs nothing by default, and it
answers the first port question on any machine in one log line. The port itself would be the largest change in the
project so far, and the evidence for it has not changed since Phase 3.1 (`docs/PHASE3_RT_PROTOTYPE.md`): RT dynamic
shadows cost +0.5 to +1.1 ms per frame at 720p and +0.8 to +2.3 ms at 1440p plus a 170 to 235 ms stall on area
entry, and the visible gain was above run-to-run noise in only one of four scenes. A Vulkan backend would remove the
interop overhead and make RT vendor-neutral, but it would not make those shadows matter more in lightmapped scenes.

Reopen the decision when a goal needs what only an engine-owned Vulkan swap chain gives: DLSS frame generation,
ray reconstruction, cross-vendor RT as a shipped feature, or a measured RT effect clearly above the noise floor.
Start then at stage 1 and re-measure before stage 3.
