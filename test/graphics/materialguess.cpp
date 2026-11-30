/*
 * Copyright (c) 2020-2023 The reone project contributors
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

#include "reone/graphics/materialguess.h"

using namespace reone::graphics;

TEST(MaterialGuess, outputs_stay_in_range) {
    for (float a = 0.0f; a <= 1.0f; a += 0.25f) {
        for (float c = 0.0f; c <= 1.0f; c += 0.25f) {
            for (int mode = 0; mode < 3; ++mode) {
                auto m = guessMaterial(glm::vec4(c, 1.0f - c, 0.5f * c, a), mode == 1, mode == 2);
                EXPECT_GE(m.roughness, 0.0f);
                EXPECT_LE(m.roughness, 1.0f);
                EXPECT_GE(m.metallic, 0.0f);
                EXPECT_LE(m.metallic, 1.0f);
            }
        }
    }
}

TEST(MaterialGuess, plain_is_matte_and_never_metallic) {
    for (float l : {0.0f, 0.5f, 1.0f}) {
        auto m = guessMaterial(glm::vec4(l, l, l, 0.0f), false, false);
        EXPECT_GE(m.roughness, 0.75f);
        EXPECT_LE(m.roughness, 0.9f);
        EXPECT_EQ(0.0f, m.metallic);
    }
}

TEST(MaterialGuess, envmapped_reflective_is_smoother_than_plain) {
    auto plain = guessMaterial(glm::vec4(0.5f, 0.5f, 0.5f, 0.0f), false, false);
    auto shiny = guessMaterial(glm::vec4(0.5f, 0.5f, 0.5f, 0.0f), true, false);
    auto masked = guessMaterial(glm::vec4(0.5f, 0.5f, 0.5f, 1.0f), true, false);
    EXPECT_LT(shiny.roughness, plain.roughness);
    EXPECT_LT(shiny.roughness, masked.roughness);
    EXPECT_EQ(0.0f, masked.metallic);
}

TEST(MaterialGuess, grey_envmapped_is_more_metallic_than_saturated) {
    auto grey = guessMaterial(glm::vec4(0.6f, 0.6f, 0.6f, 0.0f), true, false);
    auto red = guessMaterial(glm::vec4(0.9f, 0.1f, 0.1f, 0.0f), true, false);
    EXPECT_GT(grey.metallic, red.metallic);
    EXPECT_LE(grey.metallic, 0.6f);
}

TEST(MaterialGuess, bumpy_shiny_is_glossier_than_plain) {
    auto plain = guessMaterial(glm::vec4(0.5f), false, false);
    auto bumpy = guessMaterial(glm::vec4(0.5f), false, true);
    EXPECT_LT(bumpy.roughness, plain.roughness);
    EXPECT_EQ(0.0f, bumpy.metallic);
}
