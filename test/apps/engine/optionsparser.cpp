/*
 * Copyright (c) 2026 The reone project contributors
 * Copyright (c) 2026 dr-blitz
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include <chrono>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <stdexcept>
#include <string>
#include <vector>

#include "optionsparser.h"

namespace {

class TemporaryWorkingDirectory {
public:
    TemporaryWorkingDirectory() :
        _original(std::filesystem::current_path()),
        _path(_original /
              (".options-parser-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        std::filesystem::create_directories(_path);
        std::filesystem::current_path(_path);
    }

    ~TemporaryWorkingDirectory() {
        std::error_code error;
        std::filesystem::current_path(_original, error);
        std::filesystem::remove_all(_path, error);
    }

    void writeConfig(const std::string &contents) const {
        std::ofstream config(_path / "reone.cfg", std::ios::binary);
        config << contents;
    }

private:
    std::filesystem::path _original;
    std::filesystem::path _path;
};

std::unique_ptr<reone::Options> parseOptions(std::vector<std::string> arguments) {
    std::vector<char *> argv;
    argv.reserve(arguments.size());
    for (auto &argument : arguments) {
        argv.push_back(argument.data());
    }
    reone::OptionsParser parser(static_cast<int>(argv.size()), argv.data());
    return parser.parse();
}

} // namespace

TEST(OptionsParser, reads_bloom_values_from_command_line) {
    TemporaryWorkingDirectory workingDirectory;

    const auto options = parseOptions({
        "engine",
        "--bloom", "1",
        "--bloom-threshold", "1.2",
        "--bloom-intensity", "0.4",
    });

    EXPECT_TRUE(options->graphics.bloom);
    EXPECT_FLOAT_EQ(1.2f, options->graphics.bloomThreshold);
    EXPECT_FLOAT_EQ(0.4f, options->graphics.bloomIntensity);
}

TEST(OptionsParser, reads_bloom_values_from_configuration_without_command_line_flags) {
    TemporaryWorkingDirectory workingDirectory;
    workingDirectory.writeConfig("bloom=1\nbloom_threshold=1.2\nbloom_intensity=0.4\n");

    const auto options = parseOptions({"engine"});

    EXPECT_TRUE(options->graphics.bloom);
    EXPECT_FLOAT_EQ(1.2f, options->graphics.bloomThreshold);
    EXPECT_FLOAT_EQ(0.4f, options->graphics.bloomIntensity);
}

TEST(OptionsParser, reads_hyphenated_bloom_values_from_configuration) {
    TemporaryWorkingDirectory workingDirectory;
    workingDirectory.writeConfig("bloom-threshold=1.2\nbloom-intensity=0.4\n");

    const auto options = parseOptions({"engine"});

    EXPECT_FLOAT_EQ(1.2f, options->graphics.bloomThreshold);
    EXPECT_FLOAT_EQ(0.4f, options->graphics.bloomIntensity);
}

TEST(OptionsParser, help_returns_before_reading_the_configuration) {
    TemporaryWorkingDirectory workingDirectory;
    workingDirectory.writeConfig("invalid option syntax\n");

    EXPECT_FALSE(parseOptions({"engine", "--help"}));
    EXPECT_FALSE(parseOptions({"engine", "-h"}));
}

TEST(OptionsParser, reads_wheel_zoom_from_configuration) {
    TemporaryWorkingDirectory workingDirectory;
    workingDirectory.writeConfig("wheelzoom=1\n");

    const auto options = parseOptions({"engine"});

    ASSERT_TRUE(options);
    EXPECT_TRUE(options->game.wheelZoom);
}

TEST(OptionsParser, rejects_shadow_resolutions_outside_the_supported_range) {
    TemporaryWorkingDirectory workingDirectory;

    EXPECT_THROW(parseOptions({"engine", "--shadowres", "-2"}), std::invalid_argument);
    EXPECT_THROW(parseOptions({"engine", "--shadowres", "5"}), std::invalid_argument);
}

TEST(OptionsParser, non_finite_bloom_values_use_safe_defaults_and_finite_values_clamp) {
    TemporaryWorkingDirectory workingDirectory;

    const auto options = parseOptions({
        "engine",
        "--bloom-threshold", "nan",
        "--bloom-intensity", "inf",
    });

    EXPECT_FLOAT_EQ(0.8f, options->graphics.bloomThreshold);
    EXPECT_FLOAT_EQ(0.25f, options->graphics.bloomIntensity);

    const auto clamped = parseOptions({
        "engine",
        "--bloom-threshold", "9.0",
        "--bloom-intensity", "-1.0",
    });

    EXPECT_FLOAT_EQ(2.0f, clamped->graphics.bloomThreshold);
    EXPECT_FLOAT_EQ(0.0f, clamped->graphics.bloomIntensity);
}

TEST(OptionsParser, command_line_bloom_values_outrank_configuration) {
    TemporaryWorkingDirectory workingDirectory;
    workingDirectory.writeConfig("bloom=0\nbloom_threshold=1.8\nbloom_intensity=0.9\n");

    const auto options = parseOptions({
        "engine",
        "--bloom", "1",
        "--bloom-threshold", "1.2",
        "--bloom-intensity", "0.4",
    });

    EXPECT_TRUE(options->graphics.bloom);
    EXPECT_FLOAT_EQ(1.2f, options->graphics.bloomThreshold);
    EXPECT_FLOAT_EQ(0.4f, options->graphics.bloomIntensity);
}

TEST(OptionsParser, reads_auto_exposure_from_command_line_and_configuration) {
    TemporaryWorkingDirectory workingDirectory;

    const auto defaults = parseOptions({"engine"});
    EXPECT_TRUE(defaults->graphics.autoExposure);

    const auto disabledCli = parseOptions({"engine", "--auto-exposure", "0"});
    EXPECT_FALSE(disabledCli->graphics.autoExposure);

    workingDirectory.writeConfig("auto_exposure=0\n");
    const auto disabledConfig = parseOptions({"engine"});
    EXPECT_FALSE(disabledConfig->graphics.autoExposure);

    const auto overriddenCli = parseOptions({"engine", "--auto-exposure", "1"});
    EXPECT_TRUE(overriddenCli->graphics.autoExposure);

    workingDirectory.writeConfig("auto-exposure=0\n");
    const auto disabledHyphenConfig = parseOptions({"engine"});
    EXPECT_FALSE(disabledHyphenConfig->graphics.autoExposure);
}

TEST(OptionsParser, reads_taa_and_render_scale_from_command_line_and_configuration) {
    TemporaryWorkingDirectory workingDirectory;

    const auto defaults = parseOptions({"engine"});
    EXPECT_TRUE(defaults->graphics.taa);
    EXPECT_FLOAT_EQ(1.0f, defaults->graphics.renderScale);

    const auto cli = parseOptions({"engine", "--taa", "0", "--render-scale", "1.75"});
    EXPECT_FALSE(cli->graphics.taa);
    EXPECT_FLOAT_EQ(1.75f, cli->graphics.renderScale);

    const auto clamped = parseOptions({"engine", "--render-scale", "4.0"});
    EXPECT_FLOAT_EQ(2.0f, clamped->graphics.renderScale);

    workingDirectory.writeConfig("taa=0\nrender_scale=1.5\n");
    const auto fromConfig = parseOptions({"engine"});
    EXPECT_FALSE(fromConfig->graphics.taa);
    EXPECT_FLOAT_EQ(1.5f, fromConfig->graphics.renderScale);
}

TEST(OptionsParser, applies_quality_preset_and_allows_explicit_overrides) {
    TemporaryWorkingDirectory workingDirectory;
    workingDirectory.writeConfig("pbr=0\nssao=0\n");

    const auto highPreset = parseOptions({"engine", "--quality", "high"});
    EXPECT_TRUE(highPreset->graphics.pbr);
    EXPECT_EQ(1, highPreset->graphics.lighting);
    EXPECT_TRUE(highPreset->graphics.taa);
    EXPECT_FALSE(highPreset->graphics.fxaa);
    EXPECT_FLOAT_EQ(1.5f, highPreset->graphics.renderScale);
    EXPECT_EQ(4096, highPreset->graphics.shadowResolution);
    EXPECT_FLOAT_EQ(1.5f, highPreset->graphics.ssgi);

    const auto overridden = parseOptions({
        "engine",
        "--quality", "high",
        "--ssgi", "0",
        "--render-scale", "1.25",
        "--taa", "0",
    });
    EXPECT_TRUE(overridden->graphics.pbr);
    EXPECT_EQ(1, overridden->graphics.lighting);
    EXPECT_FALSE(overridden->graphics.taa);
    EXPECT_FLOAT_EQ(1.25f, overridden->graphics.renderScale);
    EXPECT_FLOAT_EQ(0.0f, overridden->graphics.ssgi);
    EXPECT_EQ(4096, overridden->graphics.shadowResolution);

    EXPECT_THROW(parseOptions({"engine", "--quality", "invalid"}), std::invalid_argument);
}

TEST(OptionsParser, reads_rt_shadows_from_command_line_configuration_and_quality_override) {
    TemporaryWorkingDirectory workingDirectory;

    const auto defaults = parseOptions({"engine"});
    EXPECT_FALSE(defaults->graphics.rtShadows);

    const auto enabledCli = parseOptions({"engine", "--rt-shadows", "1"});
    EXPECT_TRUE(enabledCli->graphics.rtShadows);

    workingDirectory.writeConfig("rt_shadows=1\n");
    const auto enabledConfig = parseOptions({"engine"});
    EXPECT_TRUE(enabledConfig->graphics.rtShadows);

    const auto disabledCli = parseOptions({"engine", "--rt-shadows", "0"});
    EXPECT_FALSE(disabledCli->graphics.rtShadows);

    const auto presetDefault = parseOptions({"engine", "--quality", "high"});
    EXPECT_FALSE(presetDefault->graphics.rtShadows);

    const auto presetOverride = parseOptions({"engine", "--quality", "high", "--rt-shadows", "1"});
    EXPECT_TRUE(presetOverride->graphics.rtShadows);
}

TEST(OptionsParser, reads_rt_reflections_from_command_line_configuration_and_quality_override) {
    TemporaryWorkingDirectory workingDirectory;

    const auto defaults = parseOptions({"engine"});
    EXPECT_FALSE(defaults->graphics.rtReflections);

    const auto enabledCli = parseOptions({"engine", "--rt-reflections", "1"});
    EXPECT_TRUE(enabledCli->graphics.rtReflections);

    workingDirectory.writeConfig("rt_reflections=1\n");
    const auto enabledConfig = parseOptions({"engine"});
    EXPECT_TRUE(enabledConfig->graphics.rtReflections);

    const auto disabledCli = parseOptions({"engine", "--rt-reflections", "0"});
    EXPECT_FALSE(disabledCli->graphics.rtReflections);

    const auto presetDefault = parseOptions({"engine", "--quality", "high"});
    EXPECT_FALSE(presetDefault->graphics.rtReflections);

    const auto presetOverride = parseOptions({"engine", "--quality", "high", "--rt-reflections", "1"});
    EXPECT_TRUE(presetOverride->graphics.rtReflections);
}

TEST(OptionsParser, reads_renderer_backend_from_command_line_and_configuration) {
    TemporaryWorkingDirectory workingDirectory;

    const auto defaults = parseOptions({"engine"});
    EXPECT_EQ(reone::graphics::RendererBackend::OpenGL, defaults->graphics.rendererBackend);

    EXPECT_EQ(reone::graphics::RendererBackend::Vulkan,
              parseOptions({"engine", "--renderer", "vulkan"})->graphics.rendererBackend);
    EXPECT_EQ(reone::graphics::RendererBackend::Vulkan,
              parseOptions({"engine", "--renderer", "VK"})->graphics.rendererBackend);
    EXPECT_EQ(reone::graphics::RendererBackend::OpenGL,
              parseOptions({"engine", "--renderer", "OpenGL"})->graphics.rendererBackend);
    EXPECT_EQ(reone::graphics::RendererBackend::OpenGL,
              parseOptions({"engine", "--renderer", "GL"})->graphics.rendererBackend);

    workingDirectory.writeConfig("renderer=vulkan\n");
    const auto fromConfig = parseOptions({"engine"});
    EXPECT_EQ(reone::graphics::RendererBackend::Vulkan, fromConfig->graphics.rendererBackend);

    const auto cliOverride = parseOptions({"engine", "--renderer", "opengl"});
    EXPECT_EQ(reone::graphics::RendererBackend::OpenGL, cliOverride->graphics.rendererBackend);

    EXPECT_THROW(parseOptions({"engine", "--renderer", "invalid"}), std::invalid_argument);
}
