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

#include <glm/gtc/matrix_transform.hpp>

#include "reone/graphics/ssgi.h"
#include "reone/graphics/velocity.h"

using namespace reone::graphics;

TEST(SSGI, still_camera_reads_the_same_pixel) {
    glm::mat4 vp = glm::perspective(1.0f, 1.5f, 0.1f, 100.0f) * glm::lookAt(glm::vec3(0, -5, 2), glm::vec3(0), glm::vec3(0, 0, 1));
    glm::vec2 uv(0.3f, 0.6f);
    auto v = reprojectVelocity(uv, 0.9f, glm::inverse(vp), vp);
    glm::vec2 prev;
    ASSERT_TRUE(reprojectGIHistory(uv, v, prev));
    EXPECT_NEAR(uv.x, prev.x, 1e-4f);
    EXPECT_NEAR(uv.y, prev.y, 1e-4f);
}

TEST(SSGI, history_off_screen_is_invalid) {
    glm::vec2 prev;
    EXPECT_FALSE(reprojectGIHistory(glm::vec2(0.1f, 0.5f), glm::vec2(0.2f, 0.0f), prev));
    EXPECT_FALSE(reprojectGIHistory(glm::vec2(0.9f, 0.5f), glm::vec2(-0.2f, 0.0f), prev));
    EXPECT_FALSE(reprojectGIHistory(glm::vec2(0.5f, 0.5f), glm::vec2(0.0f, 0.6f), prev));
    EXPECT_TRUE(reprojectGIHistory(glm::vec2(0.5f, 0.5f), glm::vec2(0.1f, -0.1f), prev));
}

TEST(SSGI, history_non_finite_is_invalid) {
    glm::vec2 prev;
    EXPECT_FALSE(reprojectGIHistory(glm::vec2(0.5f), glm::vec2(NAN, 0.0f), prev));
    EXPECT_FALSE(reprojectGIHistory(glm::vec2(0.5f), glm::vec2(0.0f, INFINITY), prev));
}

TEST(SSGI, contact_shadow_fades_at_the_border) {
    EXPECT_EQ(0.0f, contactShadowEdgeFade(glm::vec2(0.0f, 0.5f)));
    EXPECT_EQ(1.0f, contactShadowEdgeFade(glm::vec2(0.5f, 0.5f)));
    EXPECT_GT(contactShadowEdgeFade(glm::vec2(0.03f, 0.5f)), 0.0f);
    EXPECT_LT(contactShadowEdgeFade(glm::vec2(0.03f, 0.5f)), 1.0f);
}
