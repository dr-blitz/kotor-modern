/*
 * Copyright (c) 2025 The reone project contributors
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

#include <set>

#include "reone/graphics/jitter.h"

using namespace reone::graphics;

static const glm::mat4 kPerspective = glm::perspective(glm::half_pi<float>(), 16.0f / 9.0f, 0.1f, 100.0f);

TEST(Jitter, halton_matches_the_known_sequence) {
    EXPECT_FLOAT_EQ(0.5f, halton(1, 2));
    EXPECT_FLOAT_EQ(0.25f, halton(2, 2));
    EXPECT_FLOAT_EQ(0.75f, halton(3, 2));
    EXPECT_FLOAT_EQ(0.125f, halton(4, 2));
    EXPECT_NEAR(1.0f / 3.0f, halton(1, 3), 1e-6f);
    EXPECT_NEAR(2.0f / 3.0f, halton(2, 3), 1e-6f);
    EXPECT_NEAR(1.0f / 9.0f, halton(3, 3), 1e-6f);
}

TEST(Jitter, pixels_stay_inside_half_a_pixel_and_never_repeat_within_a_cycle) {
    std::set<std::pair<float, float>> seen;
    for (uint32_t frame = 0; frame < kJitterPhases; ++frame) {
        auto j = jitterPixels(frame);
        EXPECT_GE(j.x, -0.5f);
        EXPECT_LT(j.x, 0.5f);
        EXPECT_GE(j.y, -0.5f);
        EXPECT_LT(j.y, 0.5f);
        seen.insert({j.x, j.y});
    }
    EXPECT_EQ(kJitterPhases, seen.size());
}

TEST(Jitter, pattern_repeats_after_a_cycle) {
    EXPECT_EQ(jitterPixels(3), jitterPixels(3 + kJitterPhases));
}

TEST(Jitter, first_phase_is_the_halton_pair) {
    auto j = jitterPixels(0);
    EXPECT_FLOAT_EQ(0.0f, j.x);
    EXPECT_NEAR(1.0f / 3.0f - 0.5f, j.y, 1e-6f);
}

TEST(Jitter, ndc_shift_moves_right_for_positive_x_and_up_for_negative_y) {
    auto ndc = jitterNdc(glm::vec2(0.5f, 0.25f), glm::ivec2(1920, 1080));
    EXPECT_NEAR(1.0f / 1920.0f, ndc.x, 1e-7f);
    EXPECT_NEAR(-0.5f / 1080.0f, ndc.y, 1e-7f);
}

TEST(Jitter, projection_shifts_every_depth_by_the_same_ndc_amount) {
    glm::vec2 shift(0.002f, -0.004f);
    auto jittered = jitterProjection(kPerspective, shift);
    for (float z : {-0.5f, -5.0f, -90.0f}) {
        glm::vec4 view(0.3f, -0.2f, z, 1.0f);
        glm::vec4 a = kPerspective * view;
        glm::vec4 b = jittered * view;
        EXPECT_NEAR(a.x / a.w + shift.x, b.x / b.w, 1e-5f);
        EXPECT_NEAR(a.y / a.w + shift.y, b.y / b.w, 1e-5f);
        EXPECT_NEAR(a.z / a.w, b.z / b.w, 1e-6f);
    }
}

TEST(Jitter, removing_the_jitter_restores_the_projection) {
    glm::vec2 shift = jitterNdc(jitterPixels(5), glm::ivec2(1920, 1080));
    auto restored = jitterProjection(jitterProjection(kPerspective, shift), -shift);
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            EXPECT_NEAR(kPerspective[c][r], restored[c][r], 1e-5f);
        }
    }
}

TEST(Jitter, zero_jitter_leaves_the_projection_alone) {
    EXPECT_EQ(kPerspective, jitterProjection(kPerspective, glm::vec2(0.0f)));
}

TEST(StreamlineMotion, object_moving_right_points_back_to_the_left_in_pixels) {
    auto v = streamlineMotionVector(glm::vec2(0.1f, 0.0f), glm::ivec2(1920, 1080));
    EXPECT_NEAR(-192.0f, v.x, 1e-3f);
    EXPECT_NEAR(0.0f, v.y, 1e-3f);
}

TEST(StreamlineMotion, object_moving_up_points_down_the_screen) {
    auto v = streamlineMotionVector(glm::vec2(0.0f, 0.1f), glm::ivec2(1920, 1080));
    EXPECT_NEAR(0.0f, v.x, 1e-3f);
    EXPECT_NEAR(108.0f, v.y, 1e-3f);
}

TEST(StreamlineMotion, no_motion_stays_zero) {
    EXPECT_EQ(glm::vec2(0.0f), streamlineMotionVector(glm::vec2(0.0f), glm::ivec2(640, 480)));
}

TEST(StreamlineProjection, looks_down_plus_z_with_positive_w_and_zero_to_one_depth) {
    auto sl = streamlineProjection(kPerspective);
    // GL view space: the camera looks down -z, so a point 5 units ahead is at z = -5. The converted
    // projection takes view space with +z ahead.
    glm::vec4 nearPoint = sl * glm::vec4(0.0f, 0.0f, 0.1f, 1.0f);
    glm::vec4 farPoint = sl * glm::vec4(0.0f, 0.0f, 100.0f, 1.0f);
    glm::vec4 mid = sl * glm::vec4(0.0f, 0.0f, 5.0f, 1.0f);
    EXPECT_NEAR(5.0f, mid.w, 1e-5f);
    EXPECT_NEAR(0.0f, nearPoint.z / nearPoint.w, 1e-4f);
    EXPECT_NEAR(1.0f, farPoint.z / farPoint.w, 1e-4f);
}

TEST(StreamlineProjection, depth_matches_what_a_gl_depth_texture_stores) {
    auto sl = streamlineProjection(kPerspective);
    glm::vec4 gl = kPerspective * glm::vec4(0.0f, 0.0f, -5.0f, 1.0f);
    glm::vec4 d3d = sl * glm::vec4(0.0f, 0.0f, 5.0f, 1.0f);
    EXPECT_NEAR(gl.z / gl.w * 0.5f + 0.5f, d3d.z / d3d.w, 1e-6f);
}
