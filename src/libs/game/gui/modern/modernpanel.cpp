/*
 * Copyright (c) 2026 The reone project contributors
 * Copyright (c) 2026 dr-blitz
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

#include "modernpanel.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <future>
#include <string>
#include <vector>

#include "imgui.h"

#include <memory>
#include <optional>
#include <utility>

#include "reone/game/game.h"
#include "reone/game/menupresentation.h"
#include "reone/game/object/camera/feel.h"
#include "reone/gui/layout.h"
#include "reone/game/object/creature.h"
#include "reone/game/object/item.h"
#include "reone/game/party.h"
#include "reone/graphics/dlaa.h"
#include "reone/graphics/options.h"
#include "reone/graphics/rtshadows.h"
#include "reone/graphics/types.h"
#include "reone/graphics/window.h"
#include "reone/resource/di/services.h"
#include "reone/resource/director.h"
#include "reone/resource/modpatcher.h"

namespace reone {

namespace game {

namespace {

/** A size the display offers, once, with the label the panel shows for it. */
struct ResolutionEntry {
    int width {0};
    int height {0};
    int refreshRate {0};
    std::string label;
};

/**
 * The display modes the monitor offers, plus the one in use, sorted by size and
 * each size once: a mode list repeats a size at every refresh rate it offers,
 * and the panel chooses a size, not a rate.
 */
std::vector<ResolutionEntry> buildResolutions(const graphics::GraphicsOptions &options) {
    std::vector<graphics::DisplayMode> modes = graphics::Window::displayModes();
    modes.push_back({options.width, options.height, options.refreshRate});
    std::sort(modes.begin(), modes.end(), [](const auto &a, const auto &b) {
        if (a.width != b.width) {
            return a.width < b.width;
        }
        if (a.height != b.height) {
            return a.height < b.height;
        }
        return a.refreshRate < b.refreshRate;
    });

    std::vector<ResolutionEntry> entries;
    for (const auto &mode : modes) {
        if (mode.width <= 0 || mode.height <= 0) {
            continue;
        }
        const bool known = std::any_of(entries.begin(), entries.end(), [&mode](const auto &entry) {
            return entry.width == mode.width && entry.height == mode.height;
        });
        if (known) {
            continue;
        }
        entries.push_back({mode.width, mode.height, mode.refreshRate,
                           std::to_string(mode.width) + " x " + std::to_string(mode.height)});
    }
    return entries;
}

/// The amber accent of the modern look, used for headers and active controls.
const ImVec4 kAccent {0.906f, 0.698f, 0.298f, 1.0f};

/// A small section heading with the accent rule above it.
void sectionHeading(const char *text) {
    ImGui::Spacing();
    ImGui::TextColored(kAccent, "%s", text);
    ImGui::Separator();
}

int indexOf(const int *values, int count, int value, int fallback) {
    for (int i = 0; i < count; ++i) {
        if (values[i] == value) {
            return i;
        }
    }
    return fallback;
}

} // namespace

ModernPanel::~ModernPanel() {
    if (_patcherFuture.valid()) {
        _patcherFuture.wait();
    }
}

void ModernPanel::recordFrame(float dt) {
    if (!(dt > 0.0f)) {
        return;
    }
    _frameTimes[_nextFrame] = dt * 1000.0f;
    _nextFrame = (_nextFrame + 1) % kMaxFrames;
    if (_frameCount < kMaxFrames) {
        ++_frameCount;
    }
    // Mean over the recorded frames: steady, and the microsecond frame after a
    // load or a focus change cannot blow it up the way 1/dt did.
    _fps = 1000.0f / averageFrameTimeMs();
}

float ModernPanel::averageFrameTimeMs() const {
    if (_frameCount == 0) {
        return 0.0f;
    }
    float total = 0.0f;
    for (int i = 0; i < _frameCount; ++i) {
        total += _frameTimes[i];
    }
    return total / static_cast<float>(_frameCount);
}

// The mean of the slowest hundredth of the frames: what a hitch looks like,
// rather than what the average hides.
float ModernPanel::onePercentLowMs() const {
    if (_frameCount == 0) {
        return 0.0f;
    }
    std::vector<float> sorted(_frameTimes.begin(), _frameTimes.begin() + _frameCount);
    std::sort(sorted.begin(), sorted.end(), std::greater<float>());
    const int count = std::max(1, static_cast<int>(std::ceil(_frameCount * 0.01f)));
    float total = 0.0f;
    for (int i = 0; i < count; ++i) {
        total += sorted[i];
    }
    return total / static_cast<float>(count);
}

// The modern look is a pushed style scope, not a global style: the game's own
// ImGui use (the demo window) and the panel with the theme off keep the plain
// theme, and popping restores it whatever the panel drew.
void ModernPanel::pushTheme() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 5.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(9.0f, 7.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 6.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.055f, 0.063f, 0.075f, 0.97f));
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(0.10f, 0.11f, 0.13f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.906f, 0.698f, 0.298f, 0.28f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.906f, 0.698f, 0.298f, 0.42f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.906f, 0.698f, 0.298f, 0.55f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.18f, 0.22f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.906f, 0.698f, 0.298f, 0.35f));
    ImGui::PushStyleColor(ImGuiCol_CheckMark, kAccent);
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, kAccent);
    ImGui::PushStyleColor(ImGuiCol_TabActive, ImVec4(0.906f, 0.698f, 0.298f, 0.30f));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(1.0f, 1.0f, 1.0f, 0.10f));
}

void ModernPanel::popTheme() {
    ImGui::PopStyleColor(11);
    ImGui::PopStyleVar(7);
}

void ModernPanel::draw(Game &game, float dt) {
    recordFrame(dt);
    _savedSeconds = std::max(0.0f, _savedSeconds - dt);

    // The key is read from ImGui's own input, so it toggles the panel whether
    // the game or the panel has the keyboard.
    if (ImGui::IsKeyPressed(ImGuiKey_F1, false) || ImGui::IsKeyPressed(ImGuiKey_Insert, false)) {
        _open = !_open;
    }

    // Escape leaves the panel; it is no game key while the panel holds the
    // keyboard, so closing here is the only way back. Read before the window
    // draws: ImGui reads Escape as a close request for the focused window,
    // which is the title bar's close button.
    if (_open && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        _open = false;
    }
    if (_open) {
        // A panel opened takes the keyboard, so the keys pressed at it do not
        // reach the game underneath.
        if (!_wasOpen) {
            ImGui::SetNextWindowFocus();
        }
        ImGui::SetNextWindowSize(ImVec2(660.0f, 600.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImVec2(80.0f, 80.0f), ImGuiCond_FirstUseEver);
        if (game.options().graphics.modernUi) {
            pushTheme();
        }
        if (ImGui::Begin("kotor-modern", &_open)) {
            ImGui::TextColored(kAccent, "KOTOR-MODERN");
            ImGui::SameLine();
            ImGui::TextDisabled("interface  |  F1 toggles");
            ImGui::Separator();
            const auto flags = [this](int tab) {
                return _tab == tab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
            };
            if (ImGui::BeginTabBar("modern-tabs")) {
                if (ImGui::BeginTabItem("Display", nullptr, flags(0))) {
                    drawDisplayTab(game);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Graphics", nullptr, flags(1))) {
                    drawGraphicsTab(game);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Outfitter", nullptr, flags(2))) {
                    drawOutfitterTab(game);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Mods", nullptr, flags(3))) {
                    drawModsTab(game);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Console", nullptr, flags(4))) {
                    drawConsoleTab(game);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Cheats", nullptr, flags(5))) {
                    drawCheatsTab(game);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Camera", nullptr, flags(6))) {
                    drawCameraTab(game);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Performance", nullptr, flags(7))) {
                    drawPerformanceTab();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            _tab = -1;
            ImGui::Separator();
            if (ImGui::Button("Save")) {
                save(game);
                _savedSeconds = 2.0f;
            }
            ImGui::SameLine();
            if (ImGui::Button("Close")) {
                _open = false;
            }
            if (_savedSeconds > 0.0f) {
                ImGui::SameLine();
                ImGui::TextDisabled("Saved to %s", game.options().game.configurationPath.filename().string().c_str());
            }
        }
        ImGui::End();
        if (game.options().graphics.modernUi) {
            popTheme();
        }
    }

    if (game.options().graphics.watermark) {
        drawWatermark(game.options().graphics.modernUi);
    }
    _wasOpen = _open;
}

void ModernPanel::drawWatermark(bool modern) {
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    if (!viewport) {
        return;
    }
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - 12.0f, viewport->WorkPos.y + 12.0f),
                            ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(modern ? 0.5f : 0.35f);
    if (modern) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 6.0f));
    }
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                    ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                    ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                                    ImGuiWindowFlags_NoDocking;
    if (ImGui::Begin("kotor-modern badge", nullptr, flags)) {
        if (modern) {
            const ImVec2 cursor = ImGui::GetCursorScreenPos();
            const float lineHeight = ImGui::GetTextLineHeight();
            const float radius = lineHeight * 0.3f;
            ImGui::GetWindowDrawList()->AddCircleFilled(
                ImVec2(cursor.x + radius, cursor.y + lineHeight * 0.5f), radius, ImGui::GetColorU32(kAccent));
            ImGui::Dummy(ImVec2(radius * 2.0f, lineHeight));
            ImGui::SameLine();
        }
        ImGui::Text("kotor-modern | F1: settings | %.0f fps", _fps);
    }
    ImGui::End();
    if (modern) {
        ImGui::PopStyleVar(2);
    }
}

void ModernPanel::applyWindowMode(Game &game, graphics::WindowMode mode) {
    graphics::GraphicsOptions &options = game.options().graphics;
    options.windowMode = mode;
    options.fullscreen = mode == graphics::WindowMode::Fullscreen;
    if (graphics::Window *window = game.window()) {
        window->applyMode();
    }
}

void ModernPanel::applyResolution(Game &game, int width, int height) {
    graphics::GraphicsOptions &options = game.options().graphics;
    if (graphics::Window *window = game.window()) {
        window->setResolution(width, height);
    } else {
        options.width = width;
        options.height = height;
    }
}

void ModernPanel::drawDisplayTab(Game &game) {
    graphics::GraphicsOptions &options = game.options().graphics;

    int mode = static_cast<int>(options.windowMode);
    const char *modeNames[] = {"Windowed", "Borderless", "Fullscreen"};
    if (ImGui::Combo("Window mode", &mode, modeNames, IM_ARRAYSIZE(modeNames))) {
        applyWindowMode(game, static_cast<graphics::WindowMode>(mode));
    }
    if (options.windowMode == graphics::WindowMode::Borderless) {
        ImGui::TextDisabled("Borderless fills the desktop; the size below is the render size.");
    }

    const std::vector<ResolutionEntry> resolutions = buildResolutions(options);
    int current = 0;
    for (int i = 0; i < static_cast<int>(resolutions.size()); ++i) {
        if (resolutions[i].width == options.width && resolutions[i].height == options.height) {
            current = i;
            break;
        }
    }
    std::vector<const char *> labels;
    labels.reserve(resolutions.size());
    for (const auto &entry : resolutions) {
        labels.push_back(entry.label.c_str());
    }
    if (!labels.empty() && ImGui::Combo("Resolution", &current, labels.data(), static_cast<int>(labels.size()))) {
        const ResolutionEntry &chosen = resolutions[current];
        if (chosen.refreshRate > 0 && options.windowMode == graphics::WindowMode::Fullscreen) {
            options.refreshRate = chosen.refreshRate;
        }
        applyResolution(game, chosen.width, chosen.height);
    }

    ImGui::Separator();
    ImGui::Checkbox("VSync", &options.vsync);
    ImGui::SameLine();
    ImGui::TextDisabled("applies at the next swap");

    ImGui::SliderInt("Frame limit", &options.maxFps, 0, 360, options.maxFps == 0 ? "unlimited" : "%d fps");

    bool overrideFov = options.fov > 0;
    if (ImGui::Checkbox("Override field of view", &overrideFov)) {
        options.fov = overrideFov ? 90 : 0;
    }
    if (overrideFov) {
        int fov = options.fov;
        if (ImGui::SliderInt("Vertical FOV", &fov, graphics::kMinFov, graphics::kMaxFov, "%d deg")) {
            options.fov = graphics::clampFov(fov);
        }
    }
    ImGui::TextDisabled("Applies to the gameplay camera; dialogue keeps its own angle.");

    sectionHeading("Interface");
    int aspect = static_cast<int>(options.guiAspect);
    const char *aspects[] = {"Fit (4:3 safe)", "Stretch", "Fill (crop)"};
    if (ImGui::Combo("Aspect policy", &aspect, aspects, IM_ARRAYSIZE(aspects))) {
        options.guiAspect = static_cast<gui::GuiAspectPolicy>(aspect);
        game.refreshGuiLayout();
    }
    int anchor = static_cast<int>(options.guiAnchor);
    const char *anchors[] = {"Center", "Left", "Right", "Top", "Bottom",
                             "Top left", "Top right", "Bottom left", "Bottom right"};
    if (ImGui::Combo("Anchor", &anchor, anchors, IM_ARRAYSIZE(anchors))) {
        options.guiAnchor = static_cast<gui::GuiAnchor>(anchor);
        game.refreshGuiLayout();
    }
    bool hudEdges = options.guiHudAtEdges;
    if (ImGui::Checkbox("HUD at screen edges", &hudEdges)) {
        options.guiHudAtEdges = hudEdges;
        game.refreshGuiLayout();
    }
    ImGui::TextDisabled("Off keeps the HUD in the 4:3-safe area a wide screen leaves.");
    float guiScale = options.guiScale;
    if (ImGui::SliderFloat("Interface scale", &guiScale, 0.5f, 2.0f, "%.2fx")) {
        options.guiScale = guiScale;
        game.refreshGuiLayout();
    }
    ImGui::Checkbox("Modern panel look", &options.modernUi);
    ImGui::Checkbox("Corner badge", &options.watermark);
    ImGui::TextDisabled("Off leaves the screen clean; F1 or Insert still opens this panel.");
}

void ModernPanel::drawGraphicsTab(Game &game) {
    graphics::GraphicsOptions &options = game.options().graphics;

    ImGui::TextUnformatted("Quality preset:");
    ImGui::SameLine();
    if (ImGui::Button("Low")) {
        graphics::applyQualityPreset(options, graphics::QualityPreset::Low);
    }
    ImGui::SameLine();
    if (ImGui::Button("Medium")) {
        graphics::applyQualityPreset(options, graphics::QualityPreset::Medium);
    }
    ImGui::SameLine();
    if (ImGui::Button("High")) {
        graphics::applyQualityPreset(options, graphics::QualityPreset::High);
    }
    ImGui::Separator();
    ImGui::Checkbox("Shadows", &options.shadows);
    ImGui::Checkbox("Soft shadows", &options.softShadows);
    ImGui::Checkbox("Grass", &options.grass);
    ImGui::Checkbox("Particles", &options.particles);
    ImGui::Separator();
    ImGui::Checkbox("PBR pipeline", &options.pbr);
    ImGui::SameLine();
    ImGui::TextDisabled("off is Classic; the pipeline rebuilds this frame");
    ImGui::Checkbox("Bloom", &options.bloom);
    float bloomIntensity = options.bloomIntensity;
    if (ImGui::SliderFloat("Bloom intensity", &bloomIntensity, 0.0f, 1.0f, "%.2f")) {
        options.bloomIntensity = graphics::clampBloomIntensity(bloomIntensity);
    }
    float bloomThreshold = options.bloomThreshold;
    if (ImGui::SliderFloat("Bloom threshold", &bloomThreshold, 0.0f, 2.0f, "%.2f")) {
        options.bloomThreshold = graphics::clampBloomThreshold(bloomThreshold);
    }
    ImGui::Checkbox("FXAA", &options.fxaa);
    ImGui::Checkbox("Sharpen", &options.sharpen);
    const bool modernLighting = options.lighting == 1;
    ImGui::BeginDisabled(!modernLighting);
    ImGui::Checkbox("TAA", &options.taa);
    ImGui::EndDisabled();
    if (!modernLighting) {
        ImGui::SameLine();
        ImGui::TextDisabled("needs modern lighting");
    } else {
        ImGui::SameLine();
        ImGui::TextDisabled("temporal anti-aliasing; replaces FXAA");
    }
    // DLAA runs on the linear HDR frame, so it needs modern lighting; the check starts the bridge once.
    auto &dlaa = graphics::Dlaa::instance();
    const char *dlaaReason = options.lighting != 1 ? "needs modern lighting" : (dlaa.available() ? nullptr : dlaa.unavailableReason().c_str());
    ImGui::BeginDisabled(dlaaReason != nullptr);
    ImGui::Checkbox("DLAA (NVIDIA)", &options.dlaa);
    ImGui::EndDisabled();
    if (dlaaReason) {
        ImGui::SameLine();
        ImGui::TextDisabled("unavailable: %s", dlaaReason);
    } else {
        ImGui::SameLine();
        ImGui::TextDisabled("AI anti-aliasing; replaces FXAA");
    }
    // Probe only when ticked: the check starts the D3D12 backend. A failed start unticks the box and shows why.
    auto &rtShadows = graphics::RtShadows::instance();
    if (options.lighting == 1 && (options.rtShadows || options.rtReflections) && !rtShadows.available()) {
        options.rtShadows = false;
        options.rtReflections = false;
    }
    const std::string &rtShadowsError = rtShadows.unavailableReason();
    const char *rtShadowsReason = options.lighting != 1 ? "needs modern lighting" : (rtShadowsError.empty() ? nullptr : rtShadowsError.c_str());
    ImGui::BeginDisabled(rtShadowsReason != nullptr);
    ImGui::Checkbox("RT Dynamic Shadows (DXR)", &options.rtShadows);
    ImGui::EndDisabled();
    if (rtShadowsReason) {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", rtShadowsReason);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("unavailable: %s", rtShadowsReason);
    } else {
        ImGui::SameLine();
        ImGui::TextDisabled("ray-traced dynamic point light shadows");
    }
    ImGui::BeginDisabled(rtShadowsReason != nullptr);
    ImGui::Checkbox("RT Reflections (DXR)", &options.rtReflections);
    ImGui::EndDisabled();
    if (rtShadowsReason) {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", rtShadowsReason);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("unavailable: %s", rtShadowsReason);
    } else {
        ImGui::SameLine();
        ImGui::TextDisabled("selective DXR reflections on glossy/metallic surfaces");
    }
    ImGui::Checkbox("SSAO (PBR pipeline)", &options.ssao);
    ImGui::Checkbox("SSR (PBR pipeline)", &options.ssr);
    ImGui::Separator();
    // Modern lighting: the lightmap becomes irradiance, the frame stays linear
    // HDR until tone mapping, and the extra passes below only run in this mode.
    bool modernLightingEdit = options.lighting == 1;
    if (ImGui::Checkbox("Modern lighting (HDR)", &modernLightingEdit)) {
        options.lighting = modernLightingEdit ? 1 : 0;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("off is Classic; the pipeline rebuilds this frame");
    ImGui::BeginDisabled(!modernLightingEdit);
    float renderScale = options.renderScale;
    if (ImGui::SliderFloat("Render scale", &renderScale, 1.0f, 2.0f, "%.2fx")) {
        options.renderScale = graphics::clampRenderScale(renderScale);
    }
    ImGui::Checkbox("Auto Exposure", &options.autoExposure);
    float exposure = options.exposure;
    if (ImGui::SliderFloat("Exposure (EV)", &exposure, -8.0f, 8.0f, "%.2f")) {
        options.exposure = std::clamp(exposure, -8.0f, 8.0f);
    }
    float bakedLightStrength = options.bakedLightStrength;
    if (ImGui::SliderFloat("Baked light strength", &bakedLightStrength, 0.0f, 4.0f, "%.2f")) {
        options.bakedLightStrength = std::max(0.0f, bakedLightStrength);
    }
    float materialDetail = options.materialDetail;
    if (ImGui::SliderFloat("Material detail", &materialDetail, 0.0f, 2.0f, "%.2f")) {
        options.materialDetail = std::clamp(materialDetail, 0.0f, 2.0f);
    }
    float ssgi = options.ssgi;
    if (ImGui::SliderFloat("Bounce light", &ssgi, 0.0f, 2.0f, "%.2f")) {
        options.ssgi = std::clamp(ssgi, 0.0f, 2.0f);
    }
    ImGui::Checkbox("Contact shadows", &options.contactShadows);
    float shadowSoftness = options.shadowSoftness;
    if (ImGui::SliderFloat("Soft shadow size", &shadowSoftness, 0.0f, 4.0f, "%.2f")) {
        options.shadowSoftness = std::clamp(shadowSoftness, 0.0f, 4.0f);
    }
    float saberLight = options.saberLight;
    if (ImGui::SliderFloat("Lightsaber light", &saberLight, 0.0f, 2.0f, "%.2f")) {
        options.saberLight = std::clamp(saberLight, 0.0f, 2.0f);
    }
    float parallax = options.parallax;
    if (ImGui::SliderFloat("Texture depth", &parallax, 0.0f, 1.0f, "%.2f")) {
        options.parallax = std::clamp(parallax, 0.0f, 1.0f);
    }
    float subsurface = options.subsurface;
    if (ImGui::SliderFloat("Skin scattering", &subsurface, 0.0f, 1.0f, "%.2f")) {
        options.subsurface = std::clamp(subsurface, 0.0f, 1.0f);
    }
    ImGui::EndDisabled();
    ImGui::Separator();
    const int shadowResolutions[] = {512, 1024, 2048, 4096};
    const char *shadowLabels[] = {"512", "1024", "2048", "4096"};
    int shadowResolution = indexOf(shadowResolutions, IM_ARRAYSIZE(shadowResolutions), options.shadowResolution, 2);
    if (ImGui::Combo("Shadow resolution", &shadowResolution, shadowLabels, IM_ARRAYSIZE(shadowLabels))) {
        options.shadowResolution = shadowResolutions[shadowResolution];
    }
    ImGui::Separator();

    // Texture packs are chosen while resources load. Anisotropy is stored on
    // a texture when that texture is created.
    ImGui::TextDisabled("Restart to apply texture quality; anisotropy on the next texture load:");
    const int anisotropic[] = {1, 2, 4, 8, 16};
    const char *anisotropicLabels[] = {"1x", "2x", "4x", "8x", "16x"};
    int anisotropicFiltering = indexOf(anisotropic, IM_ARRAYSIZE(anisotropic), options.anisotropicFiltering, 1);
    if (ImGui::Combo("Anisotropic filtering", &anisotropicFiltering, anisotropicLabels,
                      IM_ARRAYSIZE(anisotropicLabels))) {
        options.anisotropicFiltering = anisotropic[anisotropicFiltering];
    }
    const char *qualityLabels[] = {"High", "Medium", "Low"};
    int quality = static_cast<int>(options.textureQuality);
    if (quality < 0 || quality >= IM_ARRAYSIZE(qualityLabels)) {
        quality = 0;
    }
    if (ImGui::Combo("Texture quality", &quality, qualityLabels, IM_ARRAYSIZE(qualityLabels))) {
        options.textureQuality = static_cast<graphics::TextureQuality>(quality);
    }
}

// The look a creature wears over its equipment. The armor and every
// statistic from it stay as they are; only the body model, its texture and
// the head drawn change, and the choice is kept in outfits.json.
void ModernPanel::drawOutfitterTab(Game &game) {
    std::vector<std::shared_ptr<Creature>> party;
    if (auto player = game.party().player()) {
        party.push_back(std::move(player));
    }
    for (const auto &member : game.party().members()) {
        if (member.creature && std::find(party.begin(), party.end(), member.creature) == party.end()) {
            party.push_back(member.creature);
        }
    }
    if (party.empty()) {
        ImGui::TextDisabled("No party yet: start or load a game, then come back.");
        return;
    }
    if (_outfitMember < 0 || _outfitMember >= static_cast<int>(party.size())) {
        _outfitMember = 0;
    }

    std::vector<std::string> names;
    std::vector<const char *> nameLabels;
    names.reserve(party.size());
    for (const auto &creature : party) {
        const std::string &first = creature->firstName();
        const std::string &last = creature->lastName();
        std::string name = first;
        if (!last.empty()) {
            if (!name.empty()) {
                name += ' ';
            }
            name += last;
        }
        names.push_back(name.empty() ? creature->tag() : std::move(name));
    }
    for (const auto &name : names) {
        nameLabels.push_back(name.c_str());
    }
    ImGui::Combo("Party member", &_outfitMember, nameLabels.data(), static_cast<int>(nameLabels.size()));

    Creature &creature = *party[_outfitMember];
    std::optional<OutfitOverride> current = creature.outfit();
    OutfitOverride outfit = current.value_or(OutfitOverride {});
    bool changed = false;

    // The body the look is taken from: the one equipped, or any body item
    // carried, so a robe can be worn for its look while plate gives the armour.
    std::vector<std::shared_ptr<Item>> bodies;
    std::vector<std::string> bodyLabels {"Equipped body"};
    for (const auto &equipped : creature.equipment()) {
        const std::shared_ptr<Item> &item = equipped.second;
        if (item && item->isBodyModel()) {
            bodies.push_back(item);
        }
    }
    for (const auto &item : creature.items()) {
        if (item && item->isBodyModel()) {
            bodies.push_back(item);
        }
    }
    // Each item once, by tag, so a worn and a carried copy are one choice.
    std::vector<std::shared_ptr<Item>> choices;
    for (const auto &item : bodies) {
        const bool known = std::any_of(choices.begin(), choices.end(), [&item](const auto &chosen) {
            return chosen->tag() == item->tag();
        });
        if (!known) {
            choices.push_back(item);
            bodyLabels.push_back(item->localizedName().empty() ? item->tag() : item->localizedName());
        }
    }
    int bodyIndex = 0;
    for (int i = 0; i < static_cast<int>(choices.size()); ++i) {
        if (!outfit.bodyTag.empty() && choices[i]->tag() == outfit.bodyTag) {
            bodyIndex = i + 1;
        }
    }
    std::vector<const char *> bodyItems;
    for (const auto &label : bodyLabels) {
        bodyItems.push_back(label.c_str());
    }
    if (ImGui::Combo("Body look", &bodyIndex, bodyItems.data(), static_cast<int>(bodyItems.size()))) {
        if (bodyIndex == 0) {
            outfit.bodyTag.clear();
        } else {
            const Item &body = *choices[bodyIndex - 1];
            outfit.bodyTag = body.tag();
            outfit.bodyVariation = std::max(body.bodyVariation(), 1) - 1;
            outfit.textureVariation = body.textureVariation();
        }
        changed = true;
    }

    changed |= ImGui::Checkbox("Hide headgear", &outfit.headHidden);
    changed |= ImGui::Checkbox("Hide armor", &outfit.equipmentHidden);
    ImGui::TextDisabled("Stats still come from the equipped armor.");

    ImGui::Separator();
    if (ImGui::Button("Clear outfit")) {
        outfit = OutfitOverride {};
        changed = true;
        current.reset();
    }
    ImGui::SameLine();
    ImGui::TextDisabled(current ? "Wearing an outfit." : "Wearing the equipment's own look.");

    if (changed) {
        const bool worn = !outfit.bodyTag.empty() || outfit.headHidden || outfit.equipmentHidden;
        game.setCreatureOutfit(creature, worn ? std::optional<OutfitOverride>(outfit) : std::nullopt);
    }
}

// The load order. A mod is a folder below the mods root and is mounted from
// there, so nothing is ever copied into the game directory. A change remounts
// immediately, which is enough for a lookup; a texture or model already decoded
// keeps its bytes until the next start, so every change says so.
void ModernPanel::drawModsTab(Game &game) {
    resource::IResourceDirector &director = game.services().resource.director;
    ImGui::TextDisabled("Mods root: %s", director.modsRoot().string().c_str());
    ImGui::TextDisabled("Order file: %s", director.modsFile().string().c_str());
    ImGui::Separator();

    const std::vector<resource::IResourceDirector::ModStatus> mods = director.mods();
    if (mods.empty()) {
        ImGui::TextUnformatted("No mods found.");
        ImGui::TextDisabled("Create a folder per mod below the mods root, then Rescan.");
    }

    std::optional<std::pair<std::string, bool>> pendingEnable;
    std::optional<std::pair<std::string, int>> pendingMove;
    if (!mods.empty() &&
        ImGui::BeginTable("mods", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("On", ImGuiTableColumnFlags_WidthFixed, 30.0f);
        ImGui::TableSetupColumn("Priority", ImGuiTableColumnFlags_WidthFixed, 60.0f);
        ImGui::TableSetupColumn("Mod", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Order", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < mods.size(); ++i) {
            const auto &mod = mods[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            bool enabled = mod.enabled;
            if (ImGui::Checkbox("##enabled", &enabled)) {
                pendingEnable = std::make_pair(mod.name, enabled);
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%d", mod.priority);
            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted(mod.name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("(%zu files)", mod.files);
            if (!mod.mountError.empty()) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "[error: %s]", mod.mountError.c_str());
            }
            ImGui::TableSetColumnIndex(3);
            ImGui::BeginDisabled(i == 0);
            if (ImGui::SmallButton("Up")) {
                pendingMove = std::make_pair(mod.name, +1);
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i + 1 >= mods.size());
            if (ImGui::SmallButton("Down")) {
                pendingMove = std::make_pair(mod.name, -1);
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (pendingEnable) {
        const bool saved = director.setModEnabled(pendingEnable->first, pendingEnable->second);
        _modsMessage = (pendingEnable->second ? "Enabled " : "Disabled ") + pendingEnable->first +
                       (saved ? "; saved. Restart to reload textures and models." : "; could not save.");
    } else if (pendingMove) {
        const bool saved = director.moveMod(pendingMove->first, pendingMove->second);
        _modsMessage = "Moved " + pendingMove->first +
                       (saved ? "; saved. Restart to reload textures and models." : "; could not save.");
    }

    if (ImGui::Button("Rescan")) {
        director.reloadMods();
        _modsMessage = "Rescanned and remounted.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Apply now")) {
        director.remountMods();
        _modsMessage = "Remounted. Restart to reload textures and models.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Save")) {
        _modsMessage = director.saveMods() ? "Saved." : "Could not save.";
    }
    if (!_modsMessage.empty()) {
        ImGui::TextWrapped("%s", _modsMessage.c_str());
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Collisions");
    ImGui::TextDisabled("The first mod listed wins; move it down to give the other the file.");
    const std::vector<resource::ModCollision> collisions = director.modCollisions();
    if (collisions.empty()) {
        ImGui::TextUnformatted("None among enabled mods.");
    } else if (ImGui::BeginTable("collisions", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY,
                                 ImVec2(0.0f, 140.0f))) {
        ImGui::TableSetupColumn("Resource", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Mods, winner first", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (const auto &collision : collisions) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(collision.file.c_str());
            ImGui::TableSetColumnIndex(1);
            std::string owners;
            for (const std::string &name : collision.mods) {
                owners += owners.empty() ? name : " > " + name;
            }
            ImGui::TextUnformatted(owners.c_str());
        }
        ImGui::EndTable();
    }

    if (_patcherRunning && _patcherFuture.valid() &&
        _patcherFuture.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
        const resource::ModPatchResult result = _patcherFuture.get();
        _patcherRunning = false;
        _patcherLog = result.outputLog;
        if (result.ok) {
            director.reloadMods();
            _patcherStatus = "Installed '" + result.outputModDir.filename().u8string() + "' (" +
                             std::to_string(result.extractedFiles) + " files) into " +
                             result.outputModDir.u8string() +
                             ". Enable in list & restart to reload textures/models.";
            if (result.extractedRequiresTierALayering) {
                _patcherStatus +=
                    " Warning: mod extracted dialog.tlk or modules/*.mod which Tier B does not mount yet; use Tier A for full TLK/module edits.";
            }
        } else {
            _patcherStatus = "Tier C install failed: " + (result.error.empty() ? "unknown error" : result.error);
        }
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Install TSLPatcher / HoloPatcher Mod (Tier C)")) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled(
            "Runs an external HoloPatcher/TSLPatcher CLI in a temporary staging folder and saves the resulting overlay under %s without modifying the retail game folder.",
            director.modsRoot().u8string().c_str());
        ImGui::PopTextWrapPos();

        ImGui::BeginDisabled(_patcherRunning);
        ImGui::InputText("Patcher CLI exe", _patcherExe, IM_ARRAYSIZE(_patcherExe));
        ImGui::InputText("Mod folder (tslpatchdata)", _patcherSourceDir, IM_ARRAYSIZE(_patcherSourceDir));
        ImGui::InputText("Target mod name", _patcherModName, IM_ARRAYSIZE(_patcherModName));
        ImGui::EndDisabled();

        const bool missingInput = _patcherExe[0] == '\0' ||
                                  _patcherSourceDir[0] == '\0' ||
                                  _patcherModName[0] == '\0' ||
                                  game.options().game.path.empty() ||
                                  director.modsRoot().empty();
        ImGui::BeginDisabled(missingInput || _patcherRunning);
        if (ImGui::Button("Install to Mods")) {
            resource::ModPatchRequest req;
            req.patcherExe = std::filesystem::u8path(_patcherExe);
            req.modSourceDir = std::filesystem::u8path(_patcherSourceDir);
            req.gameDir = game.options().game.path;
            req.modsRoot = director.modsRoot();
            req.targetModName = _patcherModName;
            _patcherRunning = true;
            _patcherStatus = "Running patcher...";
            _patcherLog.clear();
            _patcherFuture = std::async(std::launch::async, [req]() {
                return resource::runModPatcher(req);
            });
        }
        ImGui::EndDisabled();

        if (!_patcherStatus.empty()) {
            ImGui::TextWrapped("%s", _patcherStatus.c_str());
        }
        if (!_patcherLog.empty()) {
            if (ImGui::BeginChild("tier-c-log", ImVec2(0.0f, 110.0f), true, ImGuiWindowFlags_HorizontalScrollbar)) {
                ImGui::TextUnformatted(_patcherLog.data(), _patcherLog.data() + _patcherLog.size());
            }
            ImGui::EndChild();
        }
    }
}

// A console inside the panel: the same command table the backtick console uses,
// so a command runs through exactly the path a typed one takes.
void ModernPanel::drawConsoleTab(Game &game) {
    IConsole &console = game.console();
    if (ImGui::BeginChild("console-output", ImVec2(0.0f, 320.0f), true, ImGuiWindowFlags_HorizontalScrollbar)) {
        const std::string output = console.outputText();
        std::size_t begin = 0;
        while (begin <= output.size()) {
            const std::size_t end = output.find('\n', begin);
            const std::string_view line(output.data() + begin,
                                        (end == std::string::npos ? output.size() : end) - begin);
            ImGui::TextUnformatted(line.data(), line.data() + line.size());
            if (end == std::string::npos) {
                break;
            }
            begin = end + 1;
        }
        if (_scrollConsole) {
            ImGui::SetScrollHereY(1.0f);
            _scrollConsole = false;
        }
    }
    ImGui::EndChild();

    const bool submitted = ImGui::InputText("##command", _consoleInput.data(), _consoleInput.size(),
                                            ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("Run") || submitted) {
        game.runConsole(_consoleInput.data());
        _consoleInput[0] = '\0';
        _scrollConsole = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear")) {
        game.runConsole("clear");
    }
    ImGui::TextDisabled("Enter runs the line. `help` lists every command.");

    ImGui::Separator();
    ImGui::TextUnformatted("Commands");
    if (ImGui::BeginChild("console-commands", ImVec2(0.0f, 150.0f), true)) {
        for (const IConsole::CommandInfo &command : game.consoleCommands()) {
            ImGui::PushID(command.name.c_str());
            if (ImGui::SmallButton(command.name.c_str())) {
                game.runConsole(command.name);
                _scrollConsole = true;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s", command.description.c_str());
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
}

// Visual cheats. Every button runs a registered command by name and says which
// one, so the panel adds no second way of doing anything.
void ModernPanel::drawCheatsTab(Game &game) {
    ImGui::TextDisabled("Buttons run the console command named beside them.");
    ImGui::Separator();

    if (ImGui::Button("Heal and revive leader")) {
        game.runConsole("heal");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("heal");

    if (ImGui::Button("Invulnerability")) {
        game.runConsole("invulnerability");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("invulnerability");

    if (ImGui::Button("1000 credits")) {
        game.runConsole("givegold 1000");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("givegold 1000");

    ImGui::SetNextItemWidth(120.0f);
    ImGui::InputInt("XP", &_cheatXp);
    ImGui::SameLine();
    if (ImGui::Button("Give XP")) {
        game.runConsole("givexp " + std::to_string(std::max(0, _cheatXp)));
    }
    ImGui::SameLine();
    ImGui::TextDisabled("givexp <n>");

    ImGui::InputText("Item resref", _cheatItem, IM_ARRAYSIZE(_cheatItem));
    ImGui::SameLine();
    if (ImGui::Button("Give item") && _cheatItem[0] != '\0') {
        game.runConsole(std::string("giveitem ") + _cheatItem);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("giveitem <resref>");

    ImGui::InputText("Module", _cheatWarp, IM_ARRAYSIZE(_cheatWarp));
    ImGui::SameLine();
    if (ImGui::Button("Warp") && _cheatWarp[0] != '\0') {
        game.runConsole(std::string("warp ") + _cheatWarp);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("warp <module>");

    ImGui::InputText("Script", _cheatScript, IM_ARRAYSIZE(_cheatScript));
    ImGui::SameLine();
    if (ImGui::Button("Run script") && _cheatScript[0] != '\0') {
        game.runConsole(std::string("runscript ") + _cheatScript);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("runscript <name>");

    ImGui::Separator();
    if (ImGui::Button("Kill selected target")) {
        game.runConsole("kill");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("kill");
    if (ImGui::Button("Professional tools")) {
        game.runConsole("professionaltools");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("professionaltools");
}

// The follow camera's feel. Every value is saved as it changes: the camera
// reads the options every frame, so the change is live, and the file keeps it.
void ModernPanel::drawCameraTab(Game &game) {
    CameraOptions &feel = game.options().game.camera;
    ImGui::TextDisabled("Percentage of default camera behavior (100% = vanilla).");

    sectionHeading("Wheel zoom");
    bool wheelZoom = game.options().game.wheelZoom;
    if (ImGui::Checkbox("Mouse-wheel zoom", &wheelZoom)) {
        game.options().game.wheelZoom = wheelZoom;
        game.saveCameraOptions();
    }
    int step = feel.zoomStep;
    if (ImGui::SliderInt("Zoom step", &step, kMinZoomStepPercent, kMaxZoomStepPercent, "%d%% of authored")) {
        feel.zoomStep = clampZoomStepPercent(step);
        game.saveCameraOptions();
    }
    int out = feel.maxZoomOut;
    if (ImGui::SliderInt("Zoom out reach", &out, kMinMaxZoomOutPercent, kMaxMaxZoomOutPercent, "%d%%")) {
        feel.maxZoomOut = clampMaxZoomOutPercent(out);
        game.saveCameraOptions();
    }
    int smoothing = feel.zoomSmoothing;
    if (ImGui::SliderInt("Zoom smoothing", &smoothing, kMinZoomSmoothing, kMaxZoomSmoothing, "%d")) {
        feel.zoomSmoothing = clampZoomSmoothing(smoothing);
        game.saveCameraOptions();
    }

    sectionHeading("Turning");
    int turn = feel.turnSpeed;
    if (ImGui::SliderInt("Turn speed", &turn, kMinTurnSpeedPercent, kMaxTurnSpeedPercent, "%d%%")) {
        feel.turnSpeed = clampTurnSpeedPercent(turn);
        game.saveCameraOptions();
    }

    ImGui::Spacing();
    if (ImGui::Button("Reset to default camera")) {
        feel = CameraOptions {};
        game.saveCameraOptions();
    }
}

void ModernPanel::drawPerformanceTab() {
    const float average = averageFrameTimeMs();
    const float low = onePercentLowMs();
    ImGui::Text("Current: %.0f fps", _fps);
    ImGui::Text("Average over %d frames: %.1f fps (%.2f ms)", _frameCount, average > 0.0f ? 1000.0f / average : 0.0f,
                average);
    ImGui::Text("1%% low: %.1f fps (%.2f ms)", low > 0.0f ? 1000.0f / low : 0.0f, low);
    ImGui::Separator();

    // Oldest first, so the plot reads left to right.
    std::vector<float> plot(static_cast<size_t>(_frameCount));
    for (int i = 0; i < _frameCount; ++i) {
        plot[i] = _frameTimes[(_nextFrame - _frameCount + i + kMaxFrames) % kMaxFrames];
    }
    if (!plot.empty()) {
        ImGui::PlotLines("Frame time (ms)", plot.data(), static_cast<int>(plot.size()), 0, nullptr, 0.0f, 50.0f,
                         ImVec2(0.0f, 90.0f));
    }
}

void ModernPanel::save(Game &game) {
    const graphics::GraphicsOptions &options = game.options().graphics;
    game.saveGraphicsOptions();
    game.saveCameraOptions();
    // The size and refresh rate are start-up keys of their own, written the
    // same way the game's own options write them.
    reone::game::StartGraphicsOptions start;
    start.displayMode = {options.width, options.height, options.refreshRate};
    start.textureQuality = options.textureQuality;
    start.anisotropicFiltering = options.anisotropicFiltering;
    start.guiScale = options.guiScale;
    start.save(game.options().game.configurationPath);
}

} // namespace game

} // namespace reone
