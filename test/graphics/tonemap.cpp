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

#include "reone/graphics/tonemap.h"

using namespace reone::graphics;

TEST(Tonemap, black_stays_black) {
    auto c = tonemap(glm::vec3(0.0f), 0.0f);
    EXPECT_EQ(0.0f, c.x);
    EXPECT_EQ(0.0f, c.y);
    EXPECT_EQ(0.0f, c.z);
}

TEST(Tonemap, monotonic_in_radiance_and_exposure) {
    float prev = -1.0f;
    for (float x = 0.0f; x <= 64.0f; x += 0.01f) {
        float y = tonemap(glm::vec3(x), 0.0f).g;
        EXPECT_GE(y, prev);
        prev = y;
    }
    EXPECT_GT(tonemap(glm::vec3(0.18f), 1.0f).r, tonemap(glm::vec3(0.18f), 0.0f).r);
    EXPECT_LT(tonemap(glm::vec3(0.18f), -1.0f).r, tonemap(glm::vec3(0.18f), 0.0f).r);
}

TEST(Tonemap, bounded_by_one) {
    for (float ev : {-4.0f, 0.0f, 4.0f}) {
        auto c = tonemap(glm::vec3(1e6f, 5.0f, 0.5f), ev);
        EXPECT_LE(c.x, 1.0f);
        EXPECT_LE(c.y, 1.0f);
        EXPECT_LE(c.z, 1.0f);
    }
}

TEST(Tonemap, middle_grey_stays_near_middle_grey) {
    EXPECT_NEAR(0.18f, tonemap(glm::vec3(0.18f), 0.0f).g, 0.04f);
}

TEST(Tonemap, negative_radiance_is_black) {
    EXPECT_EQ(0.0f, tonemap(glm::vec3(-1.0f), 0.0f).r);
}
