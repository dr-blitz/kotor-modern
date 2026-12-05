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

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <system_error>
#include <vector>

#include "reone/game/menupresentation.h"
#include "reone/graphics/options.h"
#include "reone/graphics/rtshadows.h"
#include "reone/graphics/shaderregistry.h"
#include "reone/graphics/types.h"
#include "reone/graphics/uniforms.h"
#include "reone/scene/render/pipeline.h"

using namespace reone;
using namespace reone::graphics;

namespace {

class TemporaryCfgFile {
public:
    TemporaryCfgFile() :
        path(std::filesystem::temp_directory_path() /
             ("reone-rtshadows-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".cfg")) {
    }

    ~TemporaryCfgFile() {
        std::error_code error;
        std::filesystem::remove(path, error);
        auto temporary = path;
        temporary += ".tmp";
        std::filesystem::remove(temporary, error);
    }

    void write(const std::string &content) const {
        std::ofstream output(path, std::ios::binary);
        output << content;
    }

    std::string read() const {
        std::ifstream input(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    }

    std::filesystem::path path;
};

} // namespace

TEST(RtShadows, returns_empty_for_empty_candidates_or_non_finite_camera) {
    EXPECT_TRUE(selectRtShadowLights({}, glm::vec3(0.0f)).empty());

    const std::vector<RtLightCandidate> valid {{0, glm::vec3(1.0f, 0.0f, 0.0f), 10.0f, 1.0f, false, false, 1}};
    const float nan = std::numeric_limits<float>::quiet_NaN();
    EXPECT_TRUE(selectRtShadowLights(valid, glm::vec3(nan, 0.0f, 0.0f)).empty());
}

TEST(RtShadows, filters_out_static_ambient_directional_and_invalid_candidates) {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    const std::vector<RtLightCandidate> candidates {
        {-1, glm::vec3(0.0f), 10.0f, 1.0f, false, false, 1},       // negative lightIndex
        {0, glm::vec3(0.0f), 10.0f, 1.0f, false, false, 0},        // static (dynamicType == 0)
        {1, glm::vec3(0.0f), 10.0f, 1.0f, true, false, 1},         // ambientOnly
        {2, glm::vec3(0.0f), 10.0f, 1.0f, false, true, 1},         // directional
        {3, glm::vec3(0.0f), 0.0f, 1.0f, false, false, 1},         // zero radius
        {4, glm::vec3(0.0f), -5.0f, 1.0f, false, false, 1},        // negative radius
        {5, glm::vec3(0.0f), 10.0f, 0.0f, false, false, 1},        // zero multiplier
        {6, glm::vec3(0.0f), 10.0f, -2.0f, false, false, 1},       // negative multiplier
        {7, glm::vec3(nan, 0.0f, 0.0f), 10.0f, 1.0f, false, false, 1},
        {8, glm::vec3(0.0f), inf, 1.0f, false, false, 1},
        {9, glm::vec3(0.0f), 10.0f, nan, false, false, 1},
        {10, glm::vec3(2.0f, 0.0f, 0.0f), 8.0f, 1.5f, false, false, 2},
    };

    const auto selected = selectRtShadowLights(candidates, glm::vec3(0.0f));
    ASSERT_EQ(1u, selected.size());
    EXPECT_EQ(10, selected[0].lightIndex);
    EXPECT_EQ(glm::vec3(2.0f, 0.0f, 0.0f), selected[0].position);
    EXPECT_FLOAT_EQ(8.0f, selected[0].radius);
}

TEST(RtShadows, ranks_by_score_and_caps_at_max_rt_shadow_lights) {
    // Score = (multiplier * radius) / max(1.0f, distance(position, cameraPos))
    // camera at origin:
    // idx 0: (1.0 * 10.0) / max(1, 5) = 2.0
    // idx 1: (2.0 * 12.0) / max(1, 3) = 8.0
    // idx 2: (1.5 * 8.0)  / max(1, 0.25) = 12.0
    // idx 3: (1.0 * 6.0)  / max(1, 2) = 3.0
    // idx 4: (2.0 * 10.0) / max(1, 4) = 5.0
    // idx 5: (1.0 * 4.0)  / max(1, 10) = 0.4
    const std::vector<RtLightCandidate> candidates {
        {0, glm::vec3(5.0f, 0.0f, 0.0f), 10.0f, 1.0f, false, false, 1},
        {1, glm::vec3(0.0f, 3.0f, 0.0f), 12.0f, 2.0f, false, false, 1},
        {2, glm::vec3(0.25f, 0.0f, 0.0f), 8.0f, 1.5f, false, false, 1},
        {3, glm::vec3(0.0f, 0.0f, 2.0f), 6.0f, 1.0f, false, false, 1},
        {4, glm::vec3(4.0f, 0.0f, 0.0f), 10.0f, 2.0f, false, false, 1},
        {5, glm::vec3(10.0f, 0.0f, 0.0f), 4.0f, 1.0f, false, false, 1},
    };

    const auto selected = selectRtShadowLights(candidates, glm::vec3(0.0f));
    ASSERT_EQ(static_cast<std::size_t>(kMaxRtShadowLights), selected.size());
    EXPECT_EQ(2, selected[0].lightIndex);
    EXPECT_EQ(1, selected[1].lightIndex);
    EXPECT_EQ(4, selected[2].lightIndex);
    EXPECT_EQ(3, selected[3].lightIndex);
}

TEST(RtShadows, breaks_equal_score_ties_deterministically_by_ascending_light_index) {
    // Distances <= 1.0f all clamp to 1.0f, giving identical score 10.0f.
    const std::vector<RtLightCandidate> candidates {
        {9, glm::vec3(0.5f, 0.0f, 0.0f), 10.0f, 1.0f, false, false, 1},
        {2, glm::vec3(0.0f, 0.1f, 0.0f), 10.0f, 1.0f, false, false, 1},
        {7, glm::vec3(0.0f, 0.0f, 1.0f), 10.0f, 1.0f, false, false, 1},
        {4, glm::vec3(0.0f, 0.0f, 0.0f), 10.0f, 1.0f, false, false, 1},
        {1, glm::vec3(1.0f, 0.0f, 0.0f), 10.0f, 1.0f, false, false, 1},
    };

    const auto selected = selectRtShadowLights(candidates, glm::vec3(0.0f));
    ASSERT_EQ(4u, selected.size());
    EXPECT_EQ(1, selected[0].lightIndex);
    EXPECT_EQ(2, selected[1].lightIndex);
    EXPECT_EQ(4, selected[2].lightIndex);
    EXPECT_EQ(7, selected[3].lightIndex);
}

TEST(RtShadows, options_and_presets_default_rt_shadows_to_false_and_round_trip) {
    const GraphicsOptions defaults;
    EXPECT_FALSE(defaults.rtShadows);

    for (QualityPreset preset : {QualityPreset::Low, QualityPreset::Medium, QualityPreset::High}) {
        GraphicsOptions opts;
        opts.rtShadows = true;
        applyQualityPreset(opts, preset);
        EXPECT_FALSE(opts.rtShadows);
    }

    TemporaryCfgFile cfg;
    cfg.write("# kept\n");
    GraphicsOptions enabled;
    enabled.rtShadows = true;
    game::saveGraphicsOptions(cfg.path, enabled);
    EXPECT_NE(std::string::npos, cfg.read().find("rt_shadows=1"));

    GraphicsOptions disabled;
    disabled.rtShadows = false;
    game::saveGraphicsOptions(cfg.path, disabled);
    EXPECT_NE(std::string::npos, cfg.read().find("rt_shadows=0"));
}

TEST(RtShadows, options_and_presets_default_rt_reflections_to_false_and_round_trip) {
    const GraphicsOptions defaults;
    EXPECT_FALSE(defaults.rtReflections);

    for (QualityPreset preset : {QualityPreset::Low, QualityPreset::Medium, QualityPreset::High}) {
        GraphicsOptions opts;
        opts.rtReflections = true;
        applyQualityPreset(opts, preset);
        EXPECT_FALSE(opts.rtReflections);
    }

    TemporaryCfgFile cfg;
    cfg.write("# kept\n");
    GraphicsOptions enabled;
    enabled.rtReflections = true;
    game::saveGraphicsOptions(cfg.path, enabled);
    EXPECT_NE(std::string::npos, cfg.read().find("rt_reflections=1"));

    GraphicsOptions disabled;
    disabled.rtReflections = false;
    game::saveGraphicsOptions(cfg.path, disabled);
    EXPECT_NE(std::string::npos, cfg.read().find("rt_reflections=0"));
}

TEST(RtShadows, ranks_large_multiplier_times_radius_without_float_overflow) {
    const std::vector<RtLightCandidate> candidates {
        {1, glm::vec3(0.0f), 1.0e25f, 1.0e20f, false, false, 1},
        {2, glm::vec3(0.0f), 1.0e25f, 2.0e20f, false, false, 1},
    };

    const auto selected = selectRtShadowLights(candidates, glm::vec3(0.0f));
    ASSERT_EQ(2u, selected.size());
    EXPECT_EQ(2, selected[0].lightIndex);
    EXPECT_EQ(1, selected[1].lightIndex);
}

TEST(RtShadows, light_candidates_mirror_shader_lights_by_index) {
    GlobalUniformsLight lights[3];
    lights[0].position = glm::vec4(1.0f, 2.0f, 3.0f, 1.0f);
    lights[0].radius = 5.0f;
    lights[0].multiplier = 2.0f;
    lights[0].dynamicType = 1;
    lights[1].position = glm::vec4(0.0f, 0.0f, 1.0f, 0.0f);
    lights[1].ambientOnly = 1;
    lights[2].position = glm::vec4(4.0f, 0.0f, 0.0f, 1.0f);
    lights[2].radius = 8.0f;
    lights[2].dynamicType = 0;

    const auto candidates = rtLightCandidates(lights, 2);
    ASSERT_EQ(2u, candidates.size());
    EXPECT_EQ(0, candidates[0].lightIndex);
    EXPECT_EQ(glm::vec3(1.0f, 2.0f, 3.0f), candidates[0].position);
    EXPECT_FLOAT_EQ(5.0f, candidates[0].radius);
    EXPECT_FLOAT_EQ(2.0f, candidates[0].multiplier);
    EXPECT_FALSE(candidates[0].ambientOnly);
    EXPECT_FALSE(candidates[0].directional);
    EXPECT_EQ(1, candidates[0].dynamicType);
    EXPECT_EQ(1, candidates[1].lightIndex);
    EXPECT_TRUE(candidates[1].ambientOnly);
    EXPECT_TRUE(candidates[1].directional);
    EXPECT_TRUE(rtLightCandidates(lights, 0).empty());
}

TEST(RtShadows, packs_selected_light_indices_per_mask_channel) {
    EXPECT_EQ(glm::vec4(-1.0f), rtShadowLightIndices({}));
    EXPECT_EQ(glm::vec4(7.0f, 2.0f, -1.0f, -1.0f),
              rtShadowLightIndices({RtSelectedLight {7, glm::vec3(0.0f), 1.0f}, RtSelectedLight {2, glm::vec3(0.0f), 1.0f}}));
    std::vector<RtSelectedLight> five;
    for (int i = 0; i < 5; ++i) {
        five.push_back(RtSelectedLight {i + 10, glm::vec3(0.0f), 1.0f});
    }
    EXPECT_EQ(glm::vec4(10.0f, 11.0f, 12.0f, 13.0f), rtShadowLightIndices(five));
}

TEST(RtShadows, singleton_handles_missing_context_and_empty_inputs_safely) {
    EXPECT_EQ(4, kMaxRtShadowLights);

    auto &rt = RtShadows::instance();
    EXPECT_FALSE(rt.available());
    EXPECT_FALSE(rt.unavailableReason().empty());
    EXPECT_FALSE(rt.beginFrame(nullptr, glm::ivec2(0, 0)));
    EXPECT_FALSE(rt.beginFrame(nullptr, glm::ivec2(1280, 720)));
    EXPECT_FALSE(rt.frameActive(glm::ivec2(1280, 720)));
    rt.bindInputs();
    rt.bindInputs(true);
    EXPECT_FALSE(rt.evaluate(glm::mat4(1.0f), glm::mat4(1.0f), 0u, {}, {}, {}));
    EXPECT_FALSE(rt.evaluate(glm::mat4(1.0f), glm::mat4(1.0f), 1u, {RtSelectedLight {0, glm::vec3(0.0f), 5.0f}}, {}, {}));

    RtReflectionParams reflectParams;
    reflectParams.enabled = true;
    const RtEvaluateResult emptyRes = rt.evaluateFrame(glm::mat4(1.0f), glm::mat4(1.0f), 0u, {}, {}, {}, RtReflectionParams {});
    EXPECT_FALSE(emptyRes.shadowsTraced);
    EXPECT_FALSE(emptyRes.reflectionsTraced);

    const RtEvaluateResult activeRes = rt.evaluateFrame(
        glm::mat4(1.0f),
        glm::mat4(1.0f),
        1u,
        {RtSelectedLight {0, glm::vec3(0.0f), 5.0f}},
        {},
        {},
        reflectParams);
    EXPECT_FALSE(activeRes.shadowsTraced);
    EXPECT_FALSE(activeRes.reflectionsTraced);

    EXPECT_EQ(0u, rt.shadowTextureGL());
    EXPECT_EQ(0u, rt.reflectionTextureGL());
    rt.invalidateScene();
    EXPECT_FALSE(rt.beginFrame(nullptr, glm::ivec2(1280, 720)));
    rt.endFrame();
}

TEST(RtShadows, reflection_and_mesh_structs_have_expected_defaults) {
    const RtStaticMeshRef staticRef;
    EXPECT_EQ(nullptr, staticRef.mesh);
    EXPECT_EQ(glm::mat4(1.0f), staticRef.transform);
    EXPECT_EQ(glm::vec3(0.35f, 0.35f, 0.35f), staticRef.baseColor);
    EXPECT_EQ(glm::vec3(0.0f), staticRef.emissive);

    const RtDynamicMeshData dynamicMesh;
    EXPECT_TRUE(dynamicMesh.positions.empty());
    EXPECT_TRUE(dynamicMesh.indices.empty());
    EXPECT_EQ(glm::mat4(1.0f), dynamicMesh.transform);
    EXPECT_EQ(glm::vec3(0.35f, 0.35f, 0.35f), dynamicMesh.baseColor);
    EXPECT_EQ(glm::vec3(0.0f), dynamicMesh.emissive);

    const RtReflectionParams params;
    EXPECT_FALSE(params.enabled);
    EXPECT_FALSE(params.hasLitHistory);
    EXPECT_EQ(glm::vec3(0.0f), params.cameraPos);
    EXPECT_EQ(glm::vec3(0.2f), params.worldAmbient);
    EXPECT_EQ(glm::mat4(1.0f), params.prevView);
    EXPECT_EQ(glm::mat4(1.0f), params.prevViewProj);

    const RtEvaluateResult evalResult;
    EXPECT_FALSE(evalResult.shadowsTraced);
    EXPECT_FALSE(evalResult.reflectionsTraced);

    const scene::RtShadowInputs sceneInputs;
    EXPECT_FALSE(sceneInputs.reflections);
    EXPECT_EQ(glm::vec3(0.0f), sceneInputs.cameraPos);
    EXPECT_EQ(glm::vec3(0.2f), sceneInputs.worldAmbient);
    EXPECT_EQ(glm::mat4(1.0f), sceneInputs.view);
    EXPECT_EQ(glm::mat4(1.0f), sceneInputs.viewProj);
    EXPECT_EQ(glm::mat4(1.0f), sceneInputs.viewInv);
    EXPECT_EQ(glm::mat4(1.0f), sceneInputs.viewProjInv);

    EXPECT_STREQ("pbr_rt_history", ShaderProgramId::pbrRtHistory);
    EXPECT_EQ(27, TextureUnits::rtReflections);
}
