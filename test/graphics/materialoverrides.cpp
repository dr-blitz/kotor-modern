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

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

#include "reone/graphics/materialoverrides.h"
#include "reone/graphics/options.h"
#include "reone/graphics/uniforms.h"
#include "reone/resource/director.h"
#include "reone/resource/materialoverrides.h"

#include "../fixtures/resource.h"

using namespace reone::graphics;
using namespace reone::resource;

static_assert(offsetof(LocalUniforms, materialOverride) == 352,
              "LocalUniforms::materialOverride must match std140 vec4 offset in u_locals.glsl");
static_assert(sizeof(LocalUniforms) == 368,
              "LocalUniforms size must match std140 Locals UBO size");

namespace {

namespace fs = std::filesystem;

class TempDir {
public:
    TempDir() {
        static int counter = 0;
        _path = fs::temp_directory_path() /
                ("reone-matoverrides-" + std::to_string(++counter) + "-" +
                 std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        fs::create_directories(_path);
    }

    ~TempDir() {
        std::error_code error;
        fs::remove_all(_path, error);
    }

    const fs::path &path() const { return _path; }

private:
    fs::path _path;
};

void writeTextFile(const fs::path &path, const std::string &content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

fs::path findShippedMaterialsJson() {
    auto dir = fs::current_path();
    for (int i = 0; i < 4; ++i) {
        auto candidate = dir / "modern" / "materials.json";
        if (fs::is_regular_file(candidate)) {
            return candidate;
        }
        if (!dir.has_parent_path() || dir.parent_path() == dir) {
            break;
        }
        dir = dir.parent_path();
    }
    return {};
}

} // namespace

TEST(MaterialOverrides, local_uniforms_default_and_reset_sentinel) {
    LocalUniforms locals;
    EXPECT_EQ(locals.materialOverride, glm::vec4(-1.0f, -1.0f, -1.0f, 0.0f));
    locals.materialOverride = glm::vec4(0.2f, 0.8f, 1.5f, 0.0f);
    locals.reset();
    EXPECT_EQ(locals.materialOverride, glm::vec4(-1.0f, -1.0f, -1.0f, 0.0f));
}

TEST(MaterialOverrides, missing_texture_returns_negative_sentinel) {
    MaterialOverrides overrides;
    EXPECT_EQ(overrides.resolveUniform("unknown_tex"), glm::vec4(-1.0f, -1.0f, -1.0f, 0.0f));
    EXPECT_EQ(overrides.resolveUniform(""), glm::vec4(-1.0f, -1.0f, -1.0f, 0.0f));
}

TEST(MaterialOverrides, case_insensitive_and_extension_stripped_lookup) {
    MaterialOverrides overrides;
    ASSERT_TRUE(mergeMaterialOverridesFromJson(overrides, R"({
        "materials": {
            "M01AA_01.TGA": { "roughness": 0.25, "metallic": 0.9 }
        }
    })"));

    EXPECT_EQ(overrides.size(), 1u);
    EXPECT_EQ(overrides.resolveUniform("m01aa_01"), glm::vec4(0.25f, 0.9f, -1.0f, 0.0f));
    EXPECT_EQ(overrides.resolveUniform("M01AA_01.tpc"), glm::vec4(0.25f, 0.9f, -1.0f, 0.0f));
    EXPECT_EQ(overrides.resolveUniform("m01aa_01.PNG"), glm::vec4(0.25f, 0.9f, -1.0f, 0.0f));
}

TEST(MaterialOverrides, partial_field_merge_preserves_unspecified_fields) {
    MaterialOverrides overrides;
    ASSERT_TRUE(mergeMaterialOverridesFromJson(overrides, R"({
        "materials": {
            "c_hk4701": { "roughness": 0.30, "metallic": 0.85 }
        }
    })"));
    ASSERT_TRUE(mergeMaterialOverridesFromJson(overrides, R"({
        "materials": {
            "C_HK4701": { "roughness": 0.15 }
        }
    })"));
    ASSERT_TRUE(mergeMaterialOverridesFromJson(overrides, R"({
        "materials": {
            "c_hk4701.tga": { "emissive": 2.5 }
        }
    })"));

    EXPECT_EQ(overrides.resolveUniform("c_hk4701"), glm::vec4(0.15f, 0.85f, 2.5f, 0.0f));

    overrides.clear();
    EXPECT_TRUE(overrides.empty());
    EXPECT_EQ(overrides.resolveUniform("c_hk4701"), glm::vec4(-1.0f, -1.0f, -1.0f, 0.0f));
}

TEST(MaterialOverrides, clamps_ranges_and_ignores_non_finite) {
    MaterialOverrides overrides;
    ASSERT_TRUE(mergeMaterialOverridesFromJson(overrides, R"({
        "materials": {
            "low_clamp": { "roughness": -0.5, "metallic": -2.0, "emissive": -1.0 },
            "high_clamp": { "roughness": 2.5, "metallic": 3.0, "emissive": 99.0 }
        }
    })"));

    EXPECT_EQ(overrides.resolveUniform("low_clamp"), glm::vec4(0.0f, 0.0f, 0.0f, 0.0f));
    EXPECT_EQ(overrides.resolveUniform("high_clamp"), glm::vec4(1.0f, 1.0f, 16.0f, 0.0f));

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    overrides.merge("bad_floats", MaterialOverride {nan, inf, -inf});
    EXPECT_EQ(overrides.resolveUniform("bad_floats"), glm::vec4(-1.0f, -1.0f, -1.0f, 0.0f));
}

TEST(MaterialOverrides, handles_malformed_json_missing_file_and_bad_types_gracefully) {
    TempDir tmp;
    MaterialOverrides overrides;

    EXPECT_FALSE(mergeMaterialOverridesFromFile(overrides, tmp.path() / "does_not_exist.json"));
    EXPECT_TRUE(overrides.empty());

    EXPECT_FALSE(mergeMaterialOverridesFromJson(overrides, "{not valid json"));
    EXPECT_FALSE(mergeMaterialOverridesFromJson(overrides, "[]"));
    EXPECT_FALSE(mergeMaterialOverridesFromJson(overrides, R"({"materials": []})"));

    EXPECT_TRUE(mergeMaterialOverridesFromJson(overrides, R"({
        "materials": {
            "not_an_object": 42,
            "mixed_fields": { "roughness": "fast", "metallic": true, "emissive": 3 },
            "integer_fields": { "roughness": 1, "metallic": 0, "emissive": 4 }
        }
    })"));

    EXPECT_EQ(overrides.resolveUniform("not_an_object"), glm::vec4(-1.0f, -1.0f, -1.0f, 0.0f));
    EXPECT_EQ(overrides.resolveUniform("mixed_fields"), glm::vec4(-1.0f, -1.0f, 3.0f, 0.0f));
    EXPECT_EQ(overrides.resolveUniform("integer_fields"), glm::vec4(1.0f, 0.0f, 4.0f, 0.0f));
}

TEST(MaterialOverrides, resource_director_applies_mod_priority_and_reloads) {
    TempDir tmp;
    const fs::path gameDir = tmp.path() / "game";
    const fs::path modsRoot = tmp.path() / "mods";
    const fs::path modsFile = tmp.path() / "mods.json";
    fs::create_directories(gameDir);

    writeTextFile(modsRoot / "LowMod" / "materials.json", R"({
        "materials": {
            "test_mod_shared": { "roughness": 0.8, "metallic": 0.2 },
            "test_mod_low_only": { "roughness": 0.6 }
        }
    })");
    writeTextFile(modsRoot / "HighMod" / "materials.json", R"({
        "materials": {
            "test_mod_shared": { "roughness": 0.15 }
        }
    })");
    writeTextFile(modsRoot / "DisabledMod" / "materials.json", R"({
        "materials": {
            "test_mod_shared": { "roughness": 0.99, "emissive": 9.0 },
            "test_mod_disabled": { "roughness": 0.5 }
        }
    })");
    writeTextFile(modsFile, R"({
        "mods": [
            { "name": "HighMod", "enabled": true, "priority": 2 },
            { "name": "LowMod", "enabled": true, "priority": 1 },
            { "name": "DisabledMod", "enabled": false, "priority": 0 }
        ]
    })");

    GraphicsOptions graphicsOpt;
    testing::NiceMock<MockResources> resources;
    testing::NiceMock<MockResources> auxResources;
    testing::NiceMock<MockTwoDAs> twoDas;
    MaterialOverrides overrides;

    ResourceDirector director(
        GameID::TSL,
        gameDir,
        graphicsOpt,
        resources,
        auxResources,
        twoDas,
        modsRoot,
        modsFile,
        {},
        &overrides);

    director.remountMods();
    // Before loadMods, _mods is empty; load via reloadMods() / setModEnabled() flow.
    // Reconstruct with a real loadMods() via init() isn't needed if we invoke reloadMods()
    // after reading mods.json — let's test the full loadMods() path via a shaderpack-less
    // move/enable or direct ResourceDirector::init() with an empty shaderpack? Even simpler:
    // check how ResourceDirector loads mods.json via loadModSettings + scanMods in reloadMods()?
    // Note: reloadMods() preserves _mods settings; init() reads mods.json. Let's provide a
    // dummy shaderpack in CWD? No, moveMod/setModEnabled only need _mods populated, OR we can
    // write shaderpack in a temp CWD! Actually, let's test via TempDir + reloadMods? Wait:
    // reloadMods calls scanMods() which discovers folders disabled by default.
    // Let's verify both: after reloadMods() all folders exist disabled, then setModEnabled
    // enables them and moveMod sets priority!
    director.reloadMods();
    EXPECT_EQ(overrides.resolveUniform("test_mod_shared"), glm::vec4(-1.0f, -1.0f, -1.0f, 0.0f));

    ASSERT_TRUE(director.setModEnabled("LowMod", true));
    EXPECT_EQ(overrides.resolveUniform("test_mod_shared"), glm::vec4(0.8f, 0.2f, -1.0f, 0.0f));
    EXPECT_EQ(overrides.resolveUniform("test_mod_low_only"), glm::vec4(0.6f, -1.0f, -1.0f, 0.0f));

    ASSERT_TRUE(director.setModEnabled("HighMod", true));
    // Reconcile sorted newly discovered folders alphabetically: HighMod < LowMod,
    // so HighMod initially has higher priority than LowMod (priority 1 vs 0).
    // HighMod overrides roughness (0.15) while preserving LowMod's metallic (0.2).
    EXPECT_EQ(overrides.resolveUniform("test_mod_shared"), glm::vec4(0.15f, 0.2f, -1.0f, 0.0f));
    EXPECT_EQ(overrides.resolveUniform("test_mod_disabled"), glm::vec4(-1.0f, -1.0f, -1.0f, 0.0f));

    // Move LowMod above HighMod (+1): now LowMod wins over HighMod.
    ASSERT_TRUE(director.moveMod("LowMod", +1));
    EXPECT_EQ(overrides.resolveUniform("test_mod_shared"), glm::vec4(0.8f, 0.2f, -1.0f, 0.0f));

    // Update HighMod on disk, move HighMod back on top, and verify remountMods() reloads it.
    writeTextFile(modsRoot / "HighMod" / "materials.json", R"({
        "materials": {
            "test_mod_shared": { "roughness": 0.05, "emissive": 3.0 }
        }
    })");
    ASSERT_TRUE(director.moveMod("HighMod", +1));
    director.remountMods();
    EXPECT_EQ(overrides.resolveUniform("test_mod_shared"), glm::vec4(0.05f, 0.2f, 3.0f, 0.0f));
}

TEST(MaterialOverrides, shipped_modern_materials_json_parses_cleanly) {
    const fs::path path = findShippedMaterialsJson();
    ASSERT_FALSE(path.empty()) << "Could not locate modern/materials.json from " << fs::current_path();

    MaterialOverrides overrides;
    ASSERT_TRUE(mergeMaterialOverridesFromFile(overrides, path));
    EXPECT_GT(overrides.size(), 10u);

    const glm::vec4 droid = overrides.resolveUniform("c_hk4701");
    EXPECT_GE(droid.x, 0.0f);
    EXPECT_LE(droid.x, 1.0f);
    EXPECT_GE(droid.y, 0.0f);
    EXPECT_LE(droid.y, 1.0f);
    EXPECT_TRUE(std::isfinite(droid.x) && std::isfinite(droid.y));

    const glm::vec4 console = overrides.resolveUniform("plc_comp01");
    EXPECT_GT(console.z, 0.0f);
    EXPECT_LE(console.z, 16.0f);
}
