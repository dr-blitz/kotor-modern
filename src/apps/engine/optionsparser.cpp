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

#include "optionsparser.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <optional>

#include "reone/system/types.h"

using namespace boost::program_options;

using namespace reone::game;
using namespace reone::graphics;

namespace reone {

static constexpr char kConfigFilename[] = "reone.cfg";

static float positiveFiniteScale(const variables_map &vars, const char *name) {
    float value = vars[name].as<float>();
    if (!std::isfinite(value) || value <= 0.0f) {
        throw std::invalid_argument(std::string("--") + name + " must be finite and greater than zero");
    }
    return value;
}

std::unique_ptr<Options> OptionsParser::parse() {
    auto options = std::make_unique<Options>();

    int defaultLogChannels = 0;
    for (auto &channel : options->logging.channels) {
        defaultLogChannels |= static_cast<int>(channel);
    }

    // Initialize options description

    options_description descCommon;
    descCommon.add_options()                                                                                                    //
        ("game", value<std::string>(), "path to game directory")                                                                //
        ("help,h", bool_switch(), "show this help and exit")                                                                   //
        ("commands-file", value<std::string>()->default_value(""), "execute console commands from a file at startup")           //
        ("dev", value<bool>()->default_value(options->game.developer), "enable developer mode")                                 //
        ("width", value<int>()->default_value(options->graphics.width), "render width")                                         //
        ("height", value<int>()->default_value(options->graphics.height), "render height")                                      //
        ("winscale", value<int>()->default_value(options->graphics.winScale), "window scale")                                   //
        ("fullscreen", value<bool>()->default_value(options->graphics.fullscreen), "enable fullscreen")                         //
        ("windowmode", value<std::string>()->default_value(""), "windowed, borderless or fullscreen; default follows --fullscreen") //
        ("fov", value<int>()->default_value(options->graphics.fov), "gameplay camera vertical field of view in degrees, 0 for default") //
        ("refresh", value<int>()->default_value(options->graphics.refreshRate), "fullscreen refresh rate")                      //
        ("headless", value<bool>()->default_value(false), "never show the window; for scripted batch runs")                     //
        ("vsync", value<bool>()->default_value(options->graphics.vsync), "enable v-sync")                                       //
        ("watermark", value<bool>()->default_value(options->graphics.watermark), "show the kotor-modern badge")                  //
        ("maxfps", value<int>()->default_value(options->graphics.maxFps), "frame rate cap, 0 for unlimited")                    //
        ("frametrace", value<std::string>()->default_value(""), "write a Chrome trace of frame times to this path")             //
        ("modsdir", value<std::string>()->default_value(""), "folder whose subfolders are load-order mods; default <game>/mods") //
        ("modsfile", value<std::string>()->default_value(""), "load order file; default mods.json next to the configuration")   //
        ("fullresworld", value<bool>()->default_value(options->graphics.worldFullResolution), "world at full resolution")       //
        ("stretch", value<bool>()->default_value(options->graphics.stretch), "stretch to the window's shape")                   //
        ("wheelzoom", value<bool>()->default_value(options->game.wheelZoom), "zoom the follow camera with the mouse wheel")     //
        ("grass", value<bool>()->default_value(options->graphics.grass), "enable grass")                                        //
        ("shadows", value<bool>()->default_value(options->graphics.shadows), "enable shadows")                                  //
        ("softshadows", value<bool>()->default_value(options->graphics.softShadows), "enable soft shadows")                     //
        ("particles", value<bool>()->default_value(options->graphics.particles), "enable emitter particles")                    //
        ("pbr", value<bool>()->default_value(options->graphics.pbr), "enable physically-based rendering")                       //
        ("bloom", value<bool>()->default_value(options->graphics.bloom), "enable bloom")                                         //
        ("bloom-threshold", value<float>()->default_value(options->graphics.bloomThreshold), "bloom threshold")                 //
        ("bloom_threshold", value<float>()->default_value(options->graphics.bloomThreshold), "bloom threshold in configuration") //
        ("bloom-intensity", value<float>()->default_value(options->graphics.bloomIntensity), "bloom intensity")                 //
        ("bloom_intensity", value<float>()->default_value(options->graphics.bloomIntensity), "bloom intensity in configuration") //
        ("ssao", value<bool>()->default_value(options->graphics.ssao), "enable screen-space ambient occlusion")                 //
        ("ssr", value<bool>()->default_value(options->graphics.ssr), "enable screen-space reflections")                         //
        ("fxaa", value<bool>()->default_value(options->graphics.fxaa), "enable anti-aliasing")                                  //
        ("sharpen", value<bool>()->default_value(options->graphics.sharpen), "enable image sharpening")                         //
        ("taa", value<bool>()->default_value(options->graphics.taa), "modern lighting temporal anti-aliasing")                  //
        ("dlaa", value<bool>()->default_value(options->graphics.dlaa), "enable DLAA (needs modern lighting, an RTX card and the Streamline DLLs)") //
        ("quality", value<std::string>()->default_value(""), "quality preset: low, medium or high")                             //
        ("renderer", value<std::string>()->default_value(""), "graphics backend: opengl (default) or vulkan (Phase 3.2 probe/foundation)") //
        ("lighting", value<int>()->default_value(options->graphics.lighting), "0 classic, 1 modern: baked light, HDR and tone mapping") //
        ("render-scale", value<float>()->default_value(options->graphics.renderScale), "modern lighting internal render scale, 1.0 to 2.0") //
        ("render_scale", value<float>()->default_value(options->graphics.renderScale), "modern lighting internal render scale in configuration") //
        ("auto-exposure", value<bool>()->default_value(options->graphics.autoExposure), "modern lighting clamped auto-exposure") //
        ("auto_exposure", value<bool>()->default_value(options->graphics.autoExposure), "modern lighting clamped auto-exposure in configuration") //
        ("exposure", value<float>()->default_value(options->graphics.exposure), "modern lighting exposure in EV")                  //
        ("bakedlightstrength", value<float>()->default_value(options->graphics.bakedLightStrength), "modern lighting lightmap strength") //
        ("materialdetail", value<float>()->default_value(options->graphics.materialDetail), "modern lighting detail normal strength, 0 to 2") //
        ("ssgi", value<float>()->default_value(options->graphics.ssgi), "modern lighting bounce light strength, 0 off to 2")     //
        ("shadowsoftness", value<float>()->default_value(options->graphics.shadowSoftness), "modern lighting soft shadow penumbra size, 0 off to 4")   //
        ("contactshadows", value<bool>()->default_value(options->graphics.contactShadows), "modern lighting contact shadows")   //
        ("rt-shadows", value<bool>()->default_value(options->graphics.rtShadows), "modern lighting ray-traced dynamic light shadows (DXR 1.1)") //
        ("rt_shadows", value<bool>()->default_value(options->graphics.rtShadows), "modern lighting ray-traced dynamic light shadows in configuration") //
        ("rt-reflections", value<bool>()->default_value(options->graphics.rtReflections), "modern lighting selective ray-traced reflections (DXR 1.1)") //
        ("rt_reflections", value<bool>()->default_value(options->graphics.rtReflections), "modern lighting selective ray-traced reflections in configuration") //
        ("saberlight", value<float>()->default_value(options->graphics.saberLight), "modern lighting lightsaber point light strength, 0 off to 2") //
        ("parallax", value<float>()->default_value(options->graphics.parallax), "modern lighting parallax depth from diffuse textures, 0 off to 1") //
        ("subsurface", value<float>()->default_value(options->graphics.subsurface), "modern lighting skin subsurface scattering, 0 off to 1") //
        ("debugvelocity", bool_switch(), "show the PBR velocity buffer instead of the image")                                   //
        ("texquality", value<int>()->default_value(static_cast<int>(options->graphics.textureQuality)), "texture quality")      //
        ("shadowres", value<int>()->default_value(glm::log2(options->graphics.shadowResolution) - 10), "shadow map resolution") //
        ("anisofilter", value<int>()->default_value(options->graphics.anisotropicFiltering), "anisotropic filtering")           //
        ("drawdist", value<int>()->default_value(static_cast<int>(kDefaultObjectDrawDistance)), "draw distance")                //
        ("guiscale", value<float>()->default_value(options->graphics.guiScale), "GUI layout scale")                             //
        ("guitextscale", value<float>()->default_value(options->graphics.guiTextScale), "GUI text scale")                       //
        ("guidialogtextscale", value<float>()->default_value(options->graphics.guiDialogTextScale), "dialog text scale")        //
        ("guiborderscale", value<float>()->default_value(options->graphics.guiBorderScale), "GUI border scale")                 //
        ("guilistscale", value<float>()->default_value(options->graphics.guiListScale), "GUI list row scale")                   //
        ("guiaspect", value<std::string>()->default_value(""), "fit, stretch or fill: how the interface meets the screen")       //
        ("guianchor", value<std::string>()->default_value(""), "center, left, right, top, bottom or a corner")                   //
        ("hudsafe", value<bool>()->default_value(!options->graphics.guiHudAtEdges), "keep the HUD inside the interface box")     //
        ("modernui", value<bool>()->default_value(options->graphics.modernUi), "modern kotor-modern panel look")                 //
        ("musicvol", value<int>()->default_value(options->audio.musicVolume), "music volume in percents")                       //
        ("voicevol", value<int>()->default_value(options->audio.voiceVolume), "voice volume in percents")                       //
        ("soundvol", value<int>()->default_value(options->audio.soundVolume), "sound volume in percents")                       //
        ("movievol", value<int>()->default_value(options->audio.movieVolume), "movie volume in percents")                       //
        ("forcesoftware", value<bool>()->default_value(options->audio.forceSoftware), "force software sound")                   //
        ("voices2d", value<int>()->default_value(options->audio.voices2D), "number of 2D voices, half for streams")             //
        ("voices3d", value<int>()->default_value(options->audio.voices3D), "number of 3D voices")                               //
        ("envstreaming", value<bool>()->default_value(options->audio.streamedReverb), "reverb streamed 3D sounds")              //
        ("envnonstreaming", value<bool>()->default_value(options->audio.unstreamedReverb), "reverb unstreamed 3D sounds")       //
        ("logsev", value<int>()->default_value(static_cast<int>(options->logging.severity)), "minimum log severity")            //
        ("logch", value<int>()->default_value(defaultLogChannels), "log channel mask for debug and info messages");

    options_description descCmdLine {"Usage"};
    descCmdLine.add(descCommon);

    // Parse command line and configuration file

    // The command line is stored first and the configuration second: a map
    // keeps the first value a key was given, so a flag on the command line
    // outranks the same key in the configuration, which outranks the defaults.
    const auto commandLine = parse_command_line(_argc, _argv, descCmdLine);
    variables_map commandLineVars;
    store(commandLine, commandLineVars);
    if (commandLineVars["help"].as<bool>()) {
        std::cout << descCmdLine << std::endl;
        return nullptr;
    }
    variables_map vars;
    store(commandLine, vars);
    // A configuration that is there but cannot be read, whether it fails to
    // open or part way through, leaves the options at their defaults; the log
    // is not open yet, so this is said on the error stream.
    std::error_code configError;
    if (std::filesystem::exists(kConfigFilename, configError) || configError) {
        std::ifstream config(kConfigFilename);
        std::optional<parsed_options> parsed;
        if (config) {
            parsed = parse_config_file<char>(config, descCommon, true);
        }
        if (parsed && !config.bad()) {
            store(*parsed, vars);
        } else {
            std::cerr << "Unable to read the configuration at " << kConfigFilename << "; the options are left at their defaults" << std::endl;
        }
    }
    notify(vars);

    // Convert Boost options to game options

    options->game.path = vars.count("game") > 0 ? std::filesystem::path(vars["game"].as<std::string>()) : std::filesystem::current_path();
    options->game.developer = vars["dev"].as<bool>();
    options->game.wheelZoom = vars["wheelzoom"].as<bool>();
    options->game.configurationPath = std::filesystem::absolute(kConfigFilename);
    const std::string modsDir = vars["modsdir"].as<std::string>();
    options->game.modsRoot = modsDir.empty() ? options->game.path / "mods" : std::filesystem::path(modsDir);
    const std::string modsFile = vars["modsfile"].as<std::string>();
    options->game.modsFile = modsFile.empty()
                                 ? options->game.configurationPath.parent_path() / "mods.json"
                                 : std::filesystem::path(modsFile);
    options->game.menuPresentation = game::MenuPresentation::load(options->game.configurationPath);
    options->graphics.width = vars["width"].as<int>();
    options->graphics.height = vars["height"].as<int>();
    options->graphics.winScale = vars["winscale"].as<int>();
    // The window mode and the older fullscreen flag name the same thing, so
    // each is read apart: the command line alone says whether it was given
    // there, and the merged options say what the configuration holds. A mode
    // given on the command line must not be lost to a mode saved in the
    // configuration, nor a command-line --fullscreen to a saved windowmode.
    const auto modeFrom = [](const variables_map &source, const char *option) -> std::optional<WindowMode> {
        const auto text = source["windowmode"].as<std::string>();
        if (text.empty()) {
            return std::nullopt;
        }
        const auto mode = parseWindowMode(text);
        if (!mode) {
            throw std::invalid_argument(std::string(option) + " must be windowed, borderless or fullscreen, not " + text);
        }
        return mode;
    };

    WindowModeRequest windowMode;
    if (!commandLineVars["windowmode"].defaulted()) {
        windowMode.commandLineMode = modeFrom(commandLineVars, "--windowmode");
    }
    if (!commandLineVars["fullscreen"].defaulted()) {
        windowMode.commandLineFullscreen = commandLineVars["fullscreen"].as<bool>();
    }
    if (!vars["windowmode"].defaulted()) {
        windowMode.configMode = modeFrom(vars, "windowmode");
    }
    windowMode.configFullscreen = vars["fullscreen"].as<bool>();
    options->graphics.windowMode = resolveWindowMode(windowMode);
    options->graphics.fullscreen = options->graphics.windowMode == WindowMode::Fullscreen;
    options->graphics.fov = clampFov(vars["fov"].as<int>());
    options->graphics.refreshRate = vars["refresh"].as<int>();
    options->graphics.headless = vars["headless"].as<bool>();
    options->graphics.vsync = vars["vsync"].as<bool>();
    options->graphics.watermark = vars["watermark"].as<bool>();
    options->graphics.maxFps = std::clamp(vars["maxfps"].as<int>(), 0, 1000);
    options->frameTracePath = vars["frametrace"].as<std::string>();
    options->graphics.worldFullResolution = vars["fullresworld"].as<bool>();
    options->graphics.stretch = vars["stretch"].as<bool>();
    options->graphics.grass = vars["grass"].as<bool>();
    options->graphics.shadows = vars["shadows"].as<bool>();
    options->graphics.softShadows = vars["softshadows"].as<bool>();
    options->graphics.particles = vars["particles"].as<bool>();
    options->graphics.pbr = vars["pbr"].as<bool>();
    options->graphics.bloom = vars["bloom"].as<bool>();
    options->graphics.bloomThreshold = clampBloomThreshold(
        !vars["bloom-threshold"].defaulted() ? vars["bloom-threshold"].as<float>() : vars["bloom_threshold"].as<float>());
    options->graphics.bloomIntensity = clampBloomIntensity(
        !vars["bloom-intensity"].defaulted() ? vars["bloom-intensity"].as<float>() : vars["bloom_intensity"].as<float>());
    options->graphics.ssao = vars["ssao"].as<bool>();
    options->graphics.ssr = vars["ssr"].as<bool>();
    options->graphics.fxaa = vars["fxaa"].as<bool>();
    options->graphics.sharpen = vars["sharpen"].as<bool>();
    options->graphics.taa = vars["taa"].as<bool>();
    options->graphics.dlaa = vars["dlaa"].as<bool>();
    options->graphics.lighting = vars["lighting"].as<int>();
    if (options->graphics.lighting != 0 && options->graphics.lighting != 1) {
        throw std::invalid_argument("--lighting must be 0 (classic) or 1 (modern)");
    }
    options->graphics.renderScale = clampRenderScale(
        !vars["render-scale"].defaulted() ? vars["render-scale"].as<float>() : vars["render_scale"].as<float>());
    options->graphics.autoExposure =
        !vars["auto-exposure"].defaulted() ? vars["auto-exposure"].as<bool>() : vars["auto_exposure"].as<bool>();
    options->graphics.exposure = vars["exposure"].as<float>();
    if (!std::isfinite(options->graphics.exposure) || std::abs(options->graphics.exposure) > 8.0f) {
        throw std::invalid_argument("--exposure must be a finite number of EV between -8 and 8");
    }
    options->graphics.bakedLightStrength = vars["bakedlightstrength"].as<float>();
    if (!std::isfinite(options->graphics.bakedLightStrength) || options->graphics.bakedLightStrength < 0.0f) {
        throw std::invalid_argument("--bakedlightstrength must be finite and not negative");
    }
    options->graphics.materialDetail = vars["materialdetail"].as<float>();
    if (!std::isfinite(options->graphics.materialDetail)) {
        throw std::invalid_argument("--materialdetail must be finite");
    }
    options->graphics.materialDetail = std::clamp(options->graphics.materialDetail, 0.0f, 2.0f);
    options->graphics.ssgi = vars["ssgi"].as<float>();
    if (!std::isfinite(options->graphics.ssgi)) {
        throw std::invalid_argument("--ssgi must be finite");
    }
    options->graphics.ssgi = std::clamp(options->graphics.ssgi, 0.0f, 2.0f);
    options->graphics.shadowSoftness = vars["shadowsoftness"].as<float>();
    if (!std::isfinite(options->graphics.shadowSoftness)) {
        throw std::invalid_argument("--shadowsoftness must be finite");
    }
    options->graphics.shadowSoftness = std::clamp(options->graphics.shadowSoftness, 0.0f, 4.0f);
    options->graphics.contactShadows = vars["contactshadows"].as<bool>();
    options->graphics.rtShadows =
        !vars["rt-shadows"].defaulted() ? vars["rt-shadows"].as<bool>() : vars["rt_shadows"].as<bool>();
    options->graphics.rtReflections =
        !vars["rt-reflections"].defaulted() ? vars["rt-reflections"].as<bool>() : vars["rt_reflections"].as<bool>();
    options->graphics.saberLight = vars["saberlight"].as<float>();
    if (!std::isfinite(options->graphics.saberLight)) {
        throw std::invalid_argument("--saberlight must be finite");
    }
    options->graphics.saberLight = std::clamp(options->graphics.saberLight, 0.0f, 2.0f);
    options->graphics.parallax = vars["parallax"].as<float>();
    if (!std::isfinite(options->graphics.parallax)) {
        throw std::invalid_argument("--parallax must be finite");
    }
    options->graphics.parallax = std::clamp(options->graphics.parallax, 0.0f, 1.0f);
    options->graphics.subsurface = vars["subsurface"].as<float>();
    if (!std::isfinite(options->graphics.subsurface)) {
        throw std::invalid_argument("--subsurface must be finite");
    }
    options->graphics.subsurface = std::clamp(options->graphics.subsurface, 0.0f, 1.0f);
    options->graphics.debugVelocity = vars["debugvelocity"].as<bool>();
    const std::string rendererText = vars["renderer"].as<std::string>();
    if (!rendererText.empty()) {
        const auto backend = parseRendererBackend(boost::to_lower_copy(rendererText));
        if (!backend) {
            throw std::invalid_argument("--renderer must be opengl or vulkan, not " + rendererText);
        }
        options->graphics.rendererBackend = *backend;
    }
    options->graphics.textureQuality = static_cast<TextureQuality>(vars["texquality"].as<int>());
    const int shadowResolution = vars["shadowres"].as<int>();
    if (shadowResolution < -1 || shadowResolution > 4) {
        throw std::invalid_argument("--shadowres must be between -1 and 4");
    }
    options->graphics.shadowResolution = 1 << (10 + shadowResolution);

    const std::string qualityText = vars["quality"].as<std::string>();
    if (!qualityText.empty()) {
        const auto preset = parseQualityPreset(boost::to_lower_copy(qualityText));
        if (!preset) {
            throw std::invalid_argument("--quality must be low, medium or high, not " + qualityText);
        }
        applyQualityPreset(options->graphics, *preset);
        const variables_map &overrides = !commandLineVars["quality"].defaulted() ? commandLineVars : vars;
        auto isSet = [&overrides](const char *name) {
            return overrides.count(name) > 0 && !overrides[name].defaulted();
        };
        if (isSet("pbr")) options->graphics.pbr = overrides["pbr"].as<bool>();
        if (isSet("bloom")) options->graphics.bloom = overrides["bloom"].as<bool>();
        if (isSet("ssao")) options->graphics.ssao = overrides["ssao"].as<bool>();
        if (isSet("ssr")) options->graphics.ssr = overrides["ssr"].as<bool>();
        if (isSet("fxaa")) options->graphics.fxaa = overrides["fxaa"].as<bool>();
        if (isSet("sharpen")) options->graphics.sharpen = overrides["sharpen"].as<bool>();
        if (isSet("taa")) options->graphics.taa = overrides["taa"].as<bool>();
        if (isSet("lighting")) {
            options->graphics.lighting = overrides["lighting"].as<int>();
            if (options->graphics.lighting != 0 && options->graphics.lighting != 1) {
                throw std::invalid_argument("--lighting must be 0 (classic) or 1 (modern)");
            }
        }
        if (isSet("render-scale")) {
            options->graphics.renderScale = clampRenderScale(overrides["render-scale"].as<float>());
        } else if (isSet("render_scale")) {
            options->graphics.renderScale = clampRenderScale(overrides["render_scale"].as<float>());
        }
        if (isSet("auto-exposure")) {
            options->graphics.autoExposure = overrides["auto-exposure"].as<bool>();
        } else if (isSet("auto_exposure")) {
            options->graphics.autoExposure = overrides["auto_exposure"].as<bool>();
        }
        if (isSet("materialdetail")) {
            float v = overrides["materialdetail"].as<float>();
            if (!std::isfinite(v)) throw std::invalid_argument("--materialdetail must be finite");
            options->graphics.materialDetail = std::clamp(v, 0.0f, 2.0f);
        }
        if (isSet("ssgi")) {
            float v = overrides["ssgi"].as<float>();
            if (!std::isfinite(v)) throw std::invalid_argument("--ssgi must be finite");
            options->graphics.ssgi = std::clamp(v, 0.0f, 2.0f);
        }
        if (isSet("shadowsoftness")) {
            float v = overrides["shadowsoftness"].as<float>();
            if (!std::isfinite(v)) throw std::invalid_argument("--shadowsoftness must be finite");
            options->graphics.shadowSoftness = std::clamp(v, 0.0f, 4.0f);
        }
        if (isSet("contactshadows")) options->graphics.contactShadows = overrides["contactshadows"].as<bool>();
        if (isSet("rt-shadows")) {
            options->graphics.rtShadows = overrides["rt-shadows"].as<bool>();
        } else if (isSet("rt_shadows")) {
            options->graphics.rtShadows = overrides["rt_shadows"].as<bool>();
        }
        if (isSet("rt-reflections")) {
            options->graphics.rtReflections = overrides["rt-reflections"].as<bool>();
        } else if (isSet("rt_reflections")) {
            options->graphics.rtReflections = overrides["rt_reflections"].as<bool>();
        }
        if (isSet("saberlight")) {
            float v = overrides["saberlight"].as<float>();
            if (!std::isfinite(v)) throw std::invalid_argument("--saberlight must be finite");
            options->graphics.saberLight = std::clamp(v, 0.0f, 2.0f);
        }
        if (isSet("parallax")) {
            float v = overrides["parallax"].as<float>();
            if (!std::isfinite(v)) throw std::invalid_argument("--parallax must be finite");
            options->graphics.parallax = std::clamp(v, 0.0f, 1.0f);
        }
        if (isSet("subsurface")) {
            float v = overrides["subsurface"].as<float>();
            if (!std::isfinite(v)) throw std::invalid_argument("--subsurface must be finite");
            options->graphics.subsurface = std::clamp(v, 0.0f, 1.0f);
        }
        if (isSet("shadowres")) {
            const int sr = overrides["shadowres"].as<int>();
            if (sr < -1 || sr > 4) throw std::invalid_argument("--shadowres must be between -1 and 4");
            options->graphics.shadowResolution = 1 << (10 + sr);
        }
    }
    options->graphics.anisotropicFiltering = vars["anisofilter"].as<int>();
    options->graphics.drawDistance = static_cast<float>(vars["drawdist"].as<int>());
    options->graphics.guiScale = positiveFiniteScale(vars, "guiscale");
    options->graphics.guiTextScale = positiveFiniteScale(vars, "guitextscale");
    options->graphics.guiDialogTextScale = positiveFiniteScale(vars, "guidialogtextscale");
    options->graphics.guiBorderScale = positiveFiniteScale(vars, "guiborderscale");
    options->graphics.guiListScale = positiveFiniteScale(vars, "guilistscale");
    const std::string guiAspect = vars["guiaspect"].as<std::string>();
    if (!guiAspect.empty()) {
        const auto aspect = gui::parseGuiAspect(guiAspect);
        if (!aspect) {
            throw std::invalid_argument("--guiaspect must be fit, stretch or fill, not " + guiAspect);
        }
        options->graphics.guiAspect = *aspect;
    }
    const std::string guiAnchor = vars["guianchor"].as<std::string>();
    if (!guiAnchor.empty()) {
        const auto anchor = gui::parseGuiAnchor(guiAnchor);
        if (!anchor) {
            throw std::invalid_argument("--guianchor must be center, left, right, top, bottom or a corner, not " + guiAnchor);
        }
        options->graphics.guiAnchor = *anchor;
    }
    // The key names the safe area, the option the screen edges: one is the
    // other's opposite.
    options->graphics.guiHudAtEdges = !vars["hudsafe"].as<bool>();
    options->graphics.modernUi = vars["modernui"].as<bool>();
    options->audio.musicVolume = vars["musicvol"].as<int>();
    options->audio.voiceVolume = vars["voicevol"].as<int>();
    options->audio.soundVolume = vars["soundvol"].as<int>();
    options->audio.movieVolume = vars["movievol"].as<int>();
    options->audio.forceSoftware = vars["forcesoftware"].as<bool>();
    options->audio.voices2D = vars["voices2d"].as<int>();
    options->audio.voices3D = vars["voices3d"].as<int>();
    options->audio.streamedReverb = vars["envstreaming"].as<bool>();
    options->audio.unstreamedReverb = vars["envnonstreaming"].as<bool>();
    options->logging.severity = static_cast<LogSeverity>(vars["logsev"].as<int>());

    std::set<LogChannel> logChannels;
    int logChannelsMask = vars["logch"].as<int>();
    if ((logChannelsMask & static_cast<int>(LogChannel::Global)) != 0) {
        logChannels.insert(LogChannel::Global);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::Resources)) != 0) {
        logChannels.insert(LogChannel::Resources);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::Resources2)) != 0) {
        logChannels.insert(LogChannel::Resources2);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::Graphics)) != 0) {
        logChannels.insert(LogChannel::Graphics);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::Audio)) != 0) {
        logChannels.insert(LogChannel::Audio);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::GUI)) != 0) {
        logChannels.insert(LogChannel::GUI);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::Perception)) != 0) {
        logChannels.insert(LogChannel::Perception);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::Conversation)) != 0) {
        logChannels.insert(LogChannel::Conversation);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::Combat)) != 0) {
        logChannels.insert(LogChannel::Combat);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::Script)) != 0) {
        logChannels.insert(LogChannel::Script);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::Script2)) != 0) {
        logChannels.insert(LogChannel::Script2);
    }
    if ((logChannelsMask & static_cast<int>(LogChannel::Script3)) != 0) {
        logChannels.insert(LogChannel::Script3);
    }
    options->logging.channels = std::move(logChannels);

    options->commandsFile = vars["commands-file"].as<std::string>();

    return options;
}

} // namespace reone
