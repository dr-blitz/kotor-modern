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

#include <array>
#include <limits>

#include "reone/graphics/taa.h"

using namespace reone::graphics;

TEST(TAA, ycocg_roundtrip_preserves_linear_hdr_colors) {
    const std::array<glm::vec3, 6> samples {{
        {0.0f, 0.0f, 0.0f},
        {1.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f},
        {0.0f, 0.0f, 1.0f},
        {0.18f, 0.18f, 0.18f},
        {6.4f, 2.2f, 0.75f},
    }};
    for (const auto &rgb : samples) {
        const auto roundtrip = yCoCgToRgb(rgbToYCoCg(rgb));
        EXPECT_NEAR(rgb.r, roundtrip.r, 1e-5f);
        EXPECT_NEAR(rgb.g, roundtrip.g, 1e-5f);
        EXPECT_NEAR(rgb.b, roundtrip.b, 1e-5f);
    }
}

TEST(TAA, variance_clip_clamps_outlier_history_into_neighborhood_box) {
    std::array<glm::vec3, 9> neighborhood;
    neighborhood.fill(glm::vec3(0.2f, 0.25f, 0.3f));
    neighborhood[0] = glm::vec3(0.18f, 0.22f, 0.28f);
    neighborhood[8] = glm::vec3(0.22f, 0.28f, 0.32f);

    const glm::vec3 outlierHistory(4.0f, 0.0f, 0.0f);
    const glm::vec3 clipped = varianceClipYCoCg(neighborhood, outlierHistory, 1.15f);

    EXPECT_LT(clipped.r, 0.35f);
    EXPECT_GE(clipped.g, 0.15f);
    EXPECT_GE(clipped.b, 0.15f);
    EXPECT_LT(rgbToYCoCg(clipped).x, 0.35f);
}

TEST(TAA, variance_clip_preserves_in_bounds_history) {
    std::array<glm::vec3, 9> neighborhood {{
        {0.2f, 0.2f, 0.2f},
        {0.4f, 0.4f, 0.4f},
        {0.2f, 0.2f, 0.2f},
        {0.4f, 0.4f, 0.4f},
        {0.3f, 0.3f, 0.3f},
        {0.4f, 0.4f, 0.4f},
        {0.2f, 0.2f, 0.2f},
        {0.4f, 0.4f, 0.4f},
        {0.2f, 0.2f, 0.2f},
    }};
    const glm::vec3 validHistory(0.32f, 0.32f, 0.32f);
    const glm::vec3 clipped = varianceClipYCoCg(neighborhood, validHistory, 1.15f);

    EXPECT_NEAR(validHistory.r, clipped.r, 1e-5f);
    EXPECT_NEAR(validHistory.g, clipped.g, 1e-5f);
    EXPECT_NEAR(validHistory.b, clipped.b, 1e-5f);
}

TEST(TAA, camera_cut_detects_teleports_rotations_and_keeps_smooth_motion) {
    const glm::vec3 pos0(0.0f, 0.0f, 0.0f);
    const glm::vec3 fwd0(0.0f, 1.0f, 0.0f);

    EXPECT_FALSE(isCameraCut(pos0, glm::vec3(0.25f, 0.1f, 0.0f), fwd0, glm::normalize(glm::vec3(0.1f, 1.0f, 0.0f))));
    EXPECT_TRUE(isCameraCut(pos0, glm::vec3(3.0f, 0.0f, 0.0f), fwd0, fwd0));
    EXPECT_TRUE(isCameraCut(pos0, pos0, fwd0, glm::vec3(1.0f, 0.0f, 0.0f)));
    EXPECT_TRUE(isCameraCut(pos0, pos0, fwd0, -fwd0));
    EXPECT_TRUE(isCameraCut(pos0, pos0, fwd0, glm::vec3(0.0f)));

    const float nan = std::numeric_limits<float>::quiet_NaN();
    EXPECT_TRUE(isCameraCut(glm::vec3(nan, 0.0f, 0.0f), pos0, fwd0, fwd0));
}
