/*
 * Copyright (c) 2020-2023 The reone project contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

#include "reone/gui/layout.h"

#include "types.h"

namespace reone {

namespace graphics {

/** How the window meets the display. */
enum class WindowMode {
    Windowed = 0,
    Borderless = 1, /**< Fills the desktop at its own resolution. */
    Fullscreen = 2  /**< Takes the display mode nearest the size and refresh rate. */
};

enum class QualityPreset {
    Custom = 0,
    Low,
    Medium,
    High
};

enum class RendererBackend {
    OpenGL = 0,
    Vulkan = 1
};

constexpr int kMinFov = 40;
constexpr int kMaxFov = 120;
constexpr float kDefaultBloomThreshold = 0.8f;
constexpr float kDefaultBloomIntensity = 0.25f;
constexpr float kMinRenderScale = 1.0f;
constexpr float kMaxRenderScale = 2.0f;
constexpr float kDefaultRenderScale = 1.0f;

inline float clampBloomThreshold(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 2.0f) : kDefaultBloomThreshold;
}

inline float clampBloomIntensity(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : kDefaultBloomIntensity;
}

inline float clampRenderScale(float value) {
    return std::isfinite(value) ? std::clamp(value, kMinRenderScale, kMaxRenderScale) : kDefaultRenderScale;
}

inline std::optional<QualityPreset> parseQualityPreset(const std::string &text) {
    if (text == "low") {
        return QualityPreset::Low;
    }
    if (text == "medium") {
        return QualityPreset::Medium;
    }
    if (text == "high") {
        return QualityPreset::High;
    }
    return std::nullopt;
}

inline std::optional<RendererBackend> parseRendererBackend(const std::string &text) {
    if (text == "opengl" || text == "gl" || text == "0") {
        return RendererBackend::OpenGL;
    }
    if (text == "vulkan" || text == "vk" || text == "1") {
        return RendererBackend::Vulkan;
    }
    return std::nullopt;
}

inline const char *rendererBackendName(RendererBackend backend) {
    return backend == RendererBackend::Vulkan ? "vulkan" : "opengl";
}

/** A vertical field of view in degrees: 0 keeps the engine's own; else 40 to 120. */
inline int clampFov(int degrees) {
    return degrees <= 0 ? 0 : std::clamp(degrees, kMinFov, kMaxFov);
}

/** A window mode named windowed, borderless or fullscreen, or by its number 0, 1 or 2. */
inline std::optional<WindowMode> parseWindowMode(const std::string &text) {
    if (text == "windowed" || text == "0") {
        return WindowMode::Windowed;
    }
    if (text == "borderless" || text == "1") {
        return WindowMode::Borderless;
    }
    if (text == "fullscreen" || text == "2") {
        return WindowMode::Fullscreen;
    }
    return std::nullopt;
}

/** A window mode's name in the configuration file and on the command line. */
inline const char *windowModeName(WindowMode mode) {
    switch (mode) {
    case WindowMode::Borderless:
        return "borderless";
    case WindowMode::Fullscreen:
        return "fullscreen";
    case WindowMode::Windowed:
    default:
        return "windowed";
    }
}

/**
 * What the command line and the configuration file each ask the window to do.
 *
 * The two name the same thing in two ways - a mode, and the older fullscreen
 * flag - so they are read apart, and then together: an option given on the
 * command line is meant for this run, and must not be lost to a mode saved in
 * the configuration.
 */
struct WindowModeRequest {
    /** The mode the command line names, if it names one. */
    std::optional<WindowMode> commandLineMode;
    /** The fullscreen flag the command line sets, if it sets one. */
    std::optional<bool> commandLineFullscreen;
    /** The mode the configuration file names, if it names one. */
    std::optional<WindowMode> configMode;
    /** The fullscreen flag the configuration file sets. */
    bool configFullscreen {false};
};

/**
 * The mode the request asks for: a command-line mode first, then a
 * command-line fullscreen flag, then the configuration file's mode, and its
 * fullscreen flag last. A command-line `--fullscreen 1` therefore outranks a
 * `windowmode` saved in the configuration, and `--windowmode windowed`
 * outranks a saved `fullscreen=1`.
 */
inline WindowMode resolveWindowMode(const WindowModeRequest &request) {
    if (request.commandLineMode) {
        return *request.commandLineMode;
    }
    if (request.commandLineFullscreen) {
        return *request.commandLineFullscreen ? WindowMode::Fullscreen : WindowMode::Windowed;
    }
    if (request.configMode) {
        return *request.configMode;
    }
    return request.configFullscreen ? WindowMode::Fullscreen : WindowMode::Windowed;
}

struct GraphicsOptions {
    int width {1024};
    int height {768};
    int winScale {100};
    bool fullscreen {false};
    /** Kept in step with fullscreen at start; the window follows this. */
    WindowMode windowMode {WindowMode::Windowed};
    /** Vertical field of view of the gameplay camera in degrees; 0 is the engine's own. */
    int fov {0};
    /**
     * The refresh rate of the display mode fullscreen takes, at width by
     * height; none keeps the desktop's mode.
     */
    int refreshRate {0};
    /** Hide the presentation window while retaining a renderable surface. */
    bool headless {false};
    /** Draw 3D scene content: the world and scene-backed GUI panels. */
    bool sceneRender {true};
    /**
     * Draw the world at the window's pixels, which a high-density display, or
     * fullscreen on a larger desktop, has more of than width by height; off,
     * the world is drawn at width by height and stretched to them.
     */
    bool worldFullResolution {false};
    /**
     * Stretch the screen to the window's shape where the two differ; off,
     * the screen keeps its shape, as large as fits and centred between black
     * bars.
     */
    bool stretch {false};
    bool vsync {true};
    /** Show the kotor-modern badge over the game; off, the screen is clean. */
    bool watermark {false};
    /** Frame rate cap in frames per second, 0 to 1000; 0 is unlimited. */
    int maxFps {0};
    /** Ask for a debug context and log what the driver reports through KHR_debug. */
    bool debugOutput {false};
    bool grass {true};
    /**
     * Draw the shadow of the selected shadow light, or none at all.
     *
     * Off means the scene has no shadow light for the frame: no shadow pass
     * runs and no shadow term reaches the uniforms, rather than a pass that
     * renders and resolves to nothing. It exists so a comparison against
     * another build can exclude a subsystem whose two implementations are
     * known to differ, and it must therefore mean the same thing in both
     * builds - a switch that disables slightly different work on each side
     * measures itself.
     */
    bool shadows {true};
    /** A shadow's edge is filtered over neighbouring samples of the shadow map, rather than taken from one. */
    bool softShadows {true};
    /** Admit emitter particles, or leave them out of the frame entirely. */
    bool particles {true};
    /** Classic (Retro) is the opt-out. A missing config key stays on PBR. */
    bool pbr {true};
    bool bloom {false};
    float bloomThreshold {kDefaultBloomThreshold};
    float bloomIntensity {kDefaultBloomIntensity};
    bool ssao {false};
    bool ssr {false};
    bool fxaa {true};
    bool sharpen {true};
    /** Modern lighting only: temporal anti-aliasing in linear HDR space; replaces FXAA when active. */
    bool taa {true};
    /** DLAA through the optional NVIDIA Streamline runtime: needs modern lighting and an RTX card; turns FXAA off while it runs. */
    bool dlaa {false};
    /** 0 classic: the lightmap is a shadow mask and the frame is clamped to LDR; 1 modern: baked light, HDR, tone mapping. */
    int lighting {0};
    /** Modern lighting only: internal render resolution multiplier in [1.0, 2.0]. */
    float renderScale {kDefaultRenderScale};
    /** Modern lighting only: clamped GPU auto-exposure adapting to scene luminance. */
    bool autoExposure {true};
    /** Modern lighting only: exposure in EV before the tone-mapping curve. */
    float exposure {0.0f};
    /** Modern lighting only: scale of the lightmap as baked irradiance. */
    float bakedLightStrength {1.0f};
    /** Modern lighting only: strength of the detail normals derived from diffuse textures, 0 off to 2. */
    float materialDetail {1.0f};
    /** Modern lighting only: strength of the screen-space bounce light, 0 off (pass skipped) to 2. */
    float ssgi {1.0f};
    /** Modern lighting only: short screen-space ray march that grounds characters and props. */
    bool contactShadows {true};
    /** Modern lighting only: ray-traced dynamic point light shadows via DXR 1.1. */
    bool rtShadows {false};
    /** Modern lighting only: selective ray-traced reflections on glossy/metallic surfaces via DXR 1.1. */
    bool rtReflections {false};
    /** Modern lighting only: light size multiplier of the soft shadow penumbra, 0 (plain filtered edge) to 4. */
    float shadowSoftness {1.0f};
    /** Modern lighting only: a lit lightsaber casts its blade colour as a point light, 0 off to 2. */
    float saberLight {1.0f};
    /** Modern lighting only: parallax depth of the relief derived from diffuse textures, 0 off to 1. */
    float parallax {0.5f};
    /** Modern lighting only: wrap-lighting subsurface scattering on skin, 0 off to 1. */
    float subsurface {0.5f};
    /** Show the velocity buffer as the output; not persisted. */
    bool debugVelocity {false};
    /**
     * Each colour channel of the finished frame is raised to this power; 1
     * leaves the frame as drawn, less brightens it and more darkens it.
     */
    float gamma {1.0f};
    TextureQuality textureQuality {TextureQuality::High};
    int shadowResolution {2048};
    int anisotropicFiltering {2};
    float drawDistance {kDefaultObjectDrawDistance};
    float guiScale {1.0f};
    float guiTextScale {0.5f};
    float guiDialogTextScale {0.6f};
    float guiBorderScale {1.0f};
    float guiListScale {0.5f};
    /** How the 4:3 interface meets a screen of another shape; Fit keeps the authored look. */
    gui::GuiAspectPolicy guiAspect {gui::GuiAspectPolicy::Fit};
    /** Where the interface's box sits when the screen has room to spare. */
    gui::GuiAnchor guiAnchor {gui::GuiAnchor::Center};
    /**
     * HUD controls stay on the screen's edges instead of the interface box's:
     * off keeps the HUD inside the 4:3-safe area a wide screen leaves.
     */
    bool guiHudAtEdges {true};
    /** The kotor-modern panel uses its modern look; off is the plain ImGui theme. */
    bool modernUi {true};
    /** Graphics backend: OpenGL (default) or Vulkan (Phase 3.2 probe/foundation). */
    RendererBackend rendererBackend {RendererBackend::OpenGL};
    /**
     * The pointer's size: at 1 it is its image's size on an 800x600 screen,
     * growing with the screen and the GUI scale as the HUD does; by default
     * half that. Above zero and at most 8.
     */
    float cursorScale {0.5f};
};

inline void applyQualityPreset(GraphicsOptions &options, QualityPreset preset) {
    switch (preset) {
    case QualityPreset::Low:
        options.pbr = false;
        options.lighting = 0;
        options.ssao = false;
        options.ssr = false;
        options.taa = false;
        options.fxaa = true;
        options.sharpen = true;
        options.autoExposure = false;
        options.renderScale = 1.0f;
        options.bloom = false;
        options.shadowResolution = 1024;
        options.ssgi = 0.0f;
        options.contactShadows = false;
        options.rtShadows = false;
        options.rtReflections = false;
        options.shadowSoftness = 0.0f;
        options.materialDetail = 0.0f;
        options.parallax = 0.0f;
        options.subsurface = 0.0f;
        options.saberLight = 0.0f;
        break;
    case QualityPreset::Medium:
        options.pbr = true;
        options.lighting = 1;
        options.taa = true;
        options.fxaa = false;
        options.autoExposure = true;
        options.renderScale = 1.0f;
        options.ssao = true;
        options.ssr = false;
        options.bloom = true;
        options.sharpen = true;
        options.shadowResolution = 2048;
        options.shadowSoftness = 1.0f;
        options.ssgi = 0.0f;
        options.contactShadows = false;
        options.rtShadows = false;
        options.rtReflections = false;
        options.materialDetail = 1.0f;
        options.parallax = 0.5f;
        options.subsurface = 0.5f;
        options.saberLight = 1.0f;
        break;
    case QualityPreset::High:
        options.pbr = true;
        options.lighting = 1;
        options.taa = true;
        options.fxaa = false;
        options.autoExposure = true;
        options.renderScale = 1.5f;
        options.ssao = true;
        options.ssr = false;
        options.bloom = true;
        options.sharpen = true;
        options.shadowResolution = 4096;
        options.shadowSoftness = 1.5f;
        options.ssgi = 1.5f;
        options.contactShadows = true;
        options.rtShadows = false;
        options.rtReflections = false;
        options.materialDetail = 1.3f;
        options.parallax = 1.0f;
        options.subsurface = 0.8f;
        options.saberLight = 1.25f;
        break;
    case QualityPreset::Custom:
    default:
        break;
    }
}

} // namespace graphics

} // namespace reone
