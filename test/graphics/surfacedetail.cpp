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

#include "reone/graphics/surfacedetail.h"

using namespace reone::graphics;

TEST(SurfaceDetail, pom_depth_scales_and_clamps) {
    EXPECT_EQ(0.0f, pomDepth(0.0f, 1.0f));
    EXPECT_EQ(0.0f, pomDepth(1.0f, 0.0f));
    EXPECT_FLOAT_EQ(kPomDepth, pomDepth(1.0f, 1.0f));
    EXPECT_FLOAT_EQ(kPomDepth, pomDepth(5.0f, 5.0f));
    EXPECT_FLOAT_EQ(0.25f * kPomDepth, pomDepth(0.5f, 0.5f));
}

TEST(SurfaceDetail, pom_view_scale_is_capped) {
    EXPECT_FLOAT_EQ(1.0f, pomViewScale(1.0f));
    EXPECT_FLOAT_EQ(1.0f / kPomMinNdotV, pomViewScale(0.0f));
    EXPECT_FLOAT_EQ(1.0f / kPomMinNdotV, pomViewScale(-1.0f));
}

TEST(SurfaceDetail, pom_hit_on_flat_fields) {
    EXPECT_NEAR(0.5f, pomHit([](float) { return 0.5f; }), 1e-5f);
    EXPECT_NEAR(0.25f, pomHit([](float) { return 0.75f; }), 1e-5f);
    EXPECT_NEAR(1.0f, pomHit([](float) { return 0.0f; }), 1e-5f);
    EXPECT_NEAR(0.0f, pomHit([](float) { return 1.0f; }), 1e-5f);
}

TEST(SurfaceDetail, pom_hit_is_bounded_and_deeper_for_lower_fields) {
    float prev = -1.0f;
    for (float h = 1.0f; h >= 0.0f; h -= 0.05f) {
        float t = pomHit([h](float) { return h; });
        EXPECT_GE(t, 0.0f);
        EXPECT_LE(t, 1.0f);
        EXPECT_GE(t, prev);
        prev = t;
    }
}

TEST(SurfaceDetail, wrap_light_zero_subsurface_is_plain_ndotl) {
    for (float c = -1.0f; c <= 1.0f; c += 0.05f) {
        EXPECT_FLOAT_EQ(std::max(c, 0.0f), wrapLight(c, 0.0f));
    }
}

TEST(SurfaceDetail, wrap_light_is_bounded_and_monotonic) {
    for (float s = 0.0f; s <= 1.0f; s += 0.25f) {
        float prev = -1.0f;
        for (float c = -1.0f; c <= 1.0f; c += 0.01f) {
            float w = wrapLight(c, s);
            EXPECT_GE(w, 0.0f);
            EXPECT_LE(w, 1.0f);
            EXPECT_GE(w, prev);
            EXPECT_GE(w, std::max(c, 0.0f) - 1e-6f);
            prev = w;
        }
        EXPECT_FLOAT_EQ(1.0f, wrapLight(1.0f, s));
    }
}
