/*
 * Copyright (c) 2025 The reone project contributors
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

#include <gtest/gtest.h>
#include <limits>

#include "reone/graphics/options.h"

using namespace reone::graphics;

TEST(GraphicsOptions, clampFov_zero_and_negative_mean_engine_default) {
    EXPECT_EQ(0, clampFov(0));
    EXPECT_EQ(0, clampFov(-5));
}

TEST(GraphicsOptions, clampFov_limits_to_40_through_120) {
    EXPECT_EQ(40, clampFov(1));
    EXPECT_EQ(40, clampFov(39));
    EXPECT_EQ(90, clampFov(90));
    EXPECT_EQ(120, clampFov(121));
    EXPECT_EQ(120, clampFov(100000));
}

TEST(GraphicsOptions, parseWindowMode_accepts_names_and_numbers) {
    EXPECT_EQ(WindowMode::Windowed, parseWindowMode("windowed"));
    EXPECT_EQ(WindowMode::Borderless, parseWindowMode("borderless"));
    EXPECT_EQ(WindowMode::Fullscreen, parseWindowMode("fullscreen"));
    EXPECT_EQ(WindowMode::Windowed, parseWindowMode("0"));
    EXPECT_EQ(WindowMode::Borderless, parseWindowMode("1"));
    EXPECT_EQ(WindowMode::Fullscreen, parseWindowMode("2"));
}

TEST(GraphicsOptions, parseWindowMode_rejects_anything_else) {
    EXPECT_FALSE(parseWindowMode("").has_value());
    EXPECT_FALSE(parseWindowMode("3").has_value());
    EXPECT_FALSE(parseWindowMode("Borderless").has_value());
}

TEST(GraphicsOptions, resolveWindowMode_command_line_mode_outranks_a_saved_mode) {
    WindowModeRequest request;
    request.commandLineMode = WindowMode::Borderless;
    request.configMode = WindowMode::Fullscreen;
    request.configFullscreen = true;
    EXPECT_EQ(WindowMode::Borderless, resolveWindowMode(request));
}

// The bug this guards: a windowmode saved in the configuration used to
// outrank --fullscreen on the command line, so the run came up in the saved
// mode instead of the one asked for.
TEST(GraphicsOptions, resolveWindowMode_command_line_fullscreen_outranks_a_saved_mode) {
    WindowModeRequest request;
    request.commandLineFullscreen = true;
    request.configMode = WindowMode::Borderless;
    EXPECT_EQ(WindowMode::Fullscreen, resolveWindowMode(request));
}

TEST(GraphicsOptions, resolveWindowMode_command_line_fullscreen_off_is_windowed) {
    WindowModeRequest request;
    request.commandLineFullscreen = false;
    request.configMode = WindowMode::Fullscreen;
    request.configFullscreen = true;
    EXPECT_EQ(WindowMode::Windowed, resolveWindowMode(request));
}

TEST(GraphicsOptions, resolveWindowMode_command_line_mode_outranks_its_own_fullscreen_flag) {
    WindowModeRequest request;
    request.commandLineMode = WindowMode::Windowed;
    request.commandLineFullscreen = true;
    EXPECT_EQ(WindowMode::Windowed, resolveWindowMode(request));
}

TEST(GraphicsOptions, resolveWindowMode_falls_back_to_the_configuration) {
    WindowModeRequest savedMode;
    savedMode.configMode = WindowMode::Borderless;
    EXPECT_EQ(WindowMode::Borderless, resolveWindowMode(savedMode));

    WindowModeRequest savedFlag;
    savedFlag.configFullscreen = true;
    EXPECT_EQ(WindowMode::Fullscreen, resolveWindowMode(savedFlag));

    EXPECT_EQ(WindowMode::Windowed, resolveWindowMode(WindowModeRequest {}));
}

TEST(GraphicsOptions, clampBloomThreshold_clamps_finite_values_and_defaults_non_finite_values) {
    EXPECT_FLOAT_EQ(0.8f, clampBloomThreshold(0.8f));
    EXPECT_FLOAT_EQ(1.2f, clampBloomThreshold(1.2f));
    EXPECT_FLOAT_EQ(0.0f, clampBloomThreshold(-1.0f));
    EXPECT_FLOAT_EQ(2.0f, clampBloomThreshold(3.0f));
    EXPECT_FLOAT_EQ(0.8f, clampBloomThreshold(std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FLOAT_EQ(0.8f, clampBloomThreshold(std::numeric_limits<float>::infinity()));
    EXPECT_FLOAT_EQ(0.8f, clampBloomThreshold(-std::numeric_limits<float>::infinity()));
}

TEST(GraphicsOptions, clampBloomIntensity_clamps_finite_values_and_defaults_non_finite_values) {
    EXPECT_FLOAT_EQ(0.25f, clampBloomIntensity(0.25f));
    EXPECT_FLOAT_EQ(0.4f, clampBloomIntensity(0.4f));
    EXPECT_FLOAT_EQ(0.0f, clampBloomIntensity(-1.0f));
    EXPECT_FLOAT_EQ(1.0f, clampBloomIntensity(2.0f));
    EXPECT_FLOAT_EQ(0.25f, clampBloomIntensity(std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FLOAT_EQ(0.25f, clampBloomIntensity(std::numeric_limits<float>::infinity()));
    EXPECT_FLOAT_EQ(0.25f, clampBloomIntensity(-std::numeric_limits<float>::infinity()));
}

TEST(GraphicsOptions, autoExposure_defaults_to_enabled) {
    const GraphicsOptions defaults;
    EXPECT_TRUE(defaults.autoExposure);
    EXPECT_TRUE(defaults.taa);
    EXPECT_FLOAT_EQ(1.0f, defaults.renderScale);
}

TEST(GraphicsOptions, clampRenderScale_clamps_finite_values_and_defaults_non_finite_values) {
    EXPECT_FLOAT_EQ(1.0f, clampRenderScale(1.0f));
    EXPECT_FLOAT_EQ(1.5f, clampRenderScale(1.5f));
    EXPECT_FLOAT_EQ(2.0f, clampRenderScale(2.0f));
    EXPECT_FLOAT_EQ(1.0f, clampRenderScale(0.5f));
    EXPECT_FLOAT_EQ(2.0f, clampRenderScale(3.0f));
    EXPECT_FLOAT_EQ(1.0f, clampRenderScale(std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FLOAT_EQ(1.0f, clampRenderScale(std::numeric_limits<float>::infinity()));
}

TEST(GraphicsOptions, parseQualityPreset_accepts_known_presets) {
    EXPECT_EQ(QualityPreset::Low, parseQualityPreset("low"));
    EXPECT_EQ(QualityPreset::Medium, parseQualityPreset("medium"));
    EXPECT_EQ(QualityPreset::High, parseQualityPreset("high"));
    EXPECT_FALSE(parseQualityPreset("").has_value());
    EXPECT_FALSE(parseQualityPreset("ultra").has_value());
}

TEST(GraphicsOptions, applyQualityPreset_configures_low_medium_high_tiers) {
    GraphicsOptions low;
    applyQualityPreset(low, QualityPreset::Low);
    EXPECT_FALSE(low.pbr);
    EXPECT_EQ(0, low.lighting);
    EXPECT_FALSE(low.ssao);
    EXPECT_FALSE(low.taa);
    EXPECT_FALSE(low.autoExposure);
    EXPECT_FLOAT_EQ(1.0f, low.renderScale);
    EXPECT_FALSE(low.bloom);

    GraphicsOptions medium;
    applyQualityPreset(medium, QualityPreset::Medium);
    EXPECT_TRUE(medium.pbr);
    EXPECT_EQ(1, medium.lighting);
    EXPECT_TRUE(medium.taa);
    EXPECT_FALSE(medium.fxaa);
    EXPECT_TRUE(medium.autoExposure);
    EXPECT_FLOAT_EQ(1.0f, medium.renderScale);
    EXPECT_TRUE(medium.ssao);
    EXPECT_TRUE(medium.bloom);
    EXPECT_EQ(2048, medium.shadowResolution);
    EXPECT_FLOAT_EQ(0.0f, medium.ssgi);
    EXPECT_FALSE(medium.contactShadows);

    GraphicsOptions high;
    applyQualityPreset(high, QualityPreset::High);
    EXPECT_TRUE(high.pbr);
    EXPECT_EQ(1, high.lighting);
    EXPECT_TRUE(high.taa);
    EXPECT_FALSE(high.fxaa);
    EXPECT_TRUE(high.autoExposure);
    EXPECT_FLOAT_EQ(1.5f, high.renderScale);
    EXPECT_TRUE(high.ssao);
    EXPECT_TRUE(high.bloom);
    EXPECT_TRUE(high.sharpen);
    EXPECT_EQ(4096, high.shadowResolution);
    EXPECT_FLOAT_EQ(1.5f, high.shadowSoftness);
    EXPECT_FLOAT_EQ(1.5f, high.ssgi);
    EXPECT_TRUE(high.contactShadows);
    EXPECT_FLOAT_EQ(1.3f, high.materialDetail);
    EXPECT_FLOAT_EQ(1.0f, high.parallax);
    EXPECT_FLOAT_EQ(0.8f, high.subsurface);
    EXPECT_FLOAT_EQ(1.25f, high.saberLight);

    GraphicsOptions custom = high;
    applyQualityPreset(custom, QualityPreset::Custom);
    EXPECT_FLOAT_EQ(1.5f, custom.renderScale);
    EXPECT_EQ(4096, custom.shadowResolution);
}
