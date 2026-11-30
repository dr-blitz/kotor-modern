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

#include <cmath>

#include <gtest/gtest.h>

#include "reone/graphics/shadow.h"

using namespace reone::graphics;

TEST(Shadow, penumbra_is_zero_at_contact_and_grows_with_separation) {
    EXPECT_EQ(0.0f, penumbraWidth(10.0f, 10.0f, 1.0f));
    float prev = 0.0f;
    for (float r = 10.0f; r <= 20.0f; r += 0.5f) {
        float w = penumbraWidth(r, 10.0f, 1.0f);
        EXPECT_GE(w, prev);
        prev = w;
    }
    EXPECT_GT(prev, 0.0f);
    EXPECT_FLOAT_EQ(2.0f * penumbraWidth(12.0f, 10.0f, 1.0f), penumbraWidth(12.0f, 10.0f, 2.0f));
}

TEST(Shadow, penumbra_is_never_negative_or_infinite) {
    EXPECT_EQ(0.0f, penumbraWidth(5.0f, 10.0f, 1.0f));
    EXPECT_EQ(0.0f, penumbraWidth(5.0f, 10.0f, 0.0f));
    EXPECT_TRUE(std::isfinite(penumbraWidth(5.0f, 0.0f, 1.0f)));
}

TEST(Shadow, cascade_blend_is_zero_then_rises_to_one_over_the_last_tenth) {
    EXPECT_EQ(0.0f, cascadeBlendWeight(0.0f, 0.0f, 100.0f, 0.1f));
    EXPECT_EQ(0.0f, cascadeBlendWeight(90.0f, 0.0f, 100.0f, 0.1f));
    EXPECT_EQ(1.0f, cascadeBlendWeight(100.0f, 0.0f, 100.0f, 0.1f));
    EXPECT_EQ(1.0f, cascadeBlendWeight(150.0f, 0.0f, 100.0f, 0.1f));
    EXPECT_NEAR(0.5f, cascadeBlendWeight(95.0f, 0.0f, 100.0f, 0.1f), 1e-6f);
    // Range is measured from the previous cascade's far plane.
    EXPECT_EQ(0.0f, cascadeBlendWeight(54.0f, 50.0f, 100.0f, 0.1f));
    EXPECT_GT(cascadeBlendWeight(96.0f, 50.0f, 100.0f, 0.1f), 0.0f);
    float prev = 0.0f;
    for (float z = 0.0f; z <= 110.0f; z += 0.1f) {
        float w = cascadeBlendWeight(z, 0.0f, 100.0f, 0.1f);
        EXPECT_GE(w, prev);
        prev = w;
    }
}
