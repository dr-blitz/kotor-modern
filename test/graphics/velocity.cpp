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

#include "reone/graphics/velocity.h"

using namespace reone::graphics;

static const glm::mat4 kPerspective = glm::perspective(glm::half_pi<float>(), 1.0f, 0.1f, 100.0f);

TEST(Velocity, identical_matrices_give_zero) {
    glm::mat4 viewProj = kPerspective * glm::lookAt(glm::vec3(1.0f, 2.0f, 3.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    auto v = reprojectVelocity(glm::vec2(0.3f, 0.8f), 0.9f, glm::inverse(viewProj), viewProj);
    EXPECT_NEAR(0.0f, v.x, 1e-4f);
    EXPECT_NEAR(0.0f, v.y, 1e-4f);
}

TEST(Velocity, camera_translation_shifts_uv_by_the_opposite_amount) {
    // Orthographic over [-1, 1]: moving the camera 0.2 right moves everything 0.2 left in NDC, 0.1 in UV.
    glm::mat4 ortho = glm::ortho(-1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
    glm::mat4 prev = ortho;
    glm::mat4 cur = ortho * glm::translate(glm::vec3(-0.2f, 0.0f, 0.0f));
    auto v = reprojectVelocity(glm::vec2(0.5f, 0.5f), 0.5f, glm::inverse(cur), prev);
    EXPECT_NEAR(-0.1f, v.x, 1e-5f);
    EXPECT_NEAR(0.0f, v.y, 1e-5f);
}

TEST(Velocity, camera_translation_up_shifts_uv_down) {
    glm::mat4 ortho = glm::ortho(-1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
    glm::mat4 cur = ortho * glm::translate(glm::vec3(0.0f, -0.2f, 0.0f));
    auto v = reprojectVelocity(glm::vec2(0.5f, 0.5f), 0.5f, glm::inverse(cur), ortho);
    EXPECT_NEAR(0.0f, v.x, 1e-5f);
    EXPECT_NEAR(-0.1f, v.y, 1e-5f);
}

TEST(Velocity, far_plane_depth_follows_rotation_only) {
    float angle = glm::radians(2.0f);
    glm::mat4 prev = kPerspective;
    glm::mat4 cur = kPerspective * glm::rotate(angle, glm::vec3(0.0f, 1.0f, 0.0f));
    auto farV = reprojectVelocity(glm::vec2(0.5f, 0.5f), 1.0f, glm::inverse(cur), prev);
    // Turning by angle moves the view centre by tan(angle) in NDC at a 90 degree field of view.
    // The scene point at the centre came from the right: turning left moves it left (negative velocity).
    EXPECT_NEAR(-std::tan(angle) * 0.5f, farV.x, 1e-3f);
    EXPECT_NEAR(0.0f, farV.y, 1e-4f);
    // Rotation alone moves every depth by the same amount.
    auto midV = reprojectVelocity(glm::vec2(0.5f, 0.5f), 0.5f, glm::inverse(cur), prev);
    EXPECT_NEAR(farV.x, midV.x, 1e-3f);
}

TEST(VertexVelocity, static_object_and_static_camera_give_zero) {
    glm::mat4 viewProj = kPerspective * glm::lookAt(glm::vec3(0.0f, 2.0f, 5.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 model = glm::translate(glm::vec3(1.0f, 0.0f, -1.0f));
    glm::vec3 p(0.3f, 0.5f, 0.1f);
    auto v = vertexVelocity(p, model, viewProj, p, model, viewProj);
    EXPECT_NEAR(0.0f, v.x, 1e-6f);
    EXPECT_NEAR(0.0f, v.y, 1e-6f);
}

TEST(VertexVelocity, object_translation_shifts_uv_by_the_move) {
    // Orthographic over [-1, 1]: an object that moved 0.2 right is 0.1 further right in UV.
    glm::mat4 ortho = glm::ortho(-1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
    glm::vec3 p(0.0f);
    auto v = vertexVelocity(p, glm::translate(glm::vec3(0.2f, 0.0f, 0.0f)), ortho, p, glm::mat4(1.0f), ortho);
    EXPECT_NEAR(0.1f, v.x, 1e-6f);
    EXPECT_NEAR(0.0f, v.y, 1e-6f);
}

TEST(VertexVelocity, skinned_vertex_follows_its_own_bone_motion) {
    // The bone palettes moved the vertex up by 0.4 between the frames; the model did not move.
    glm::mat4 ortho = glm::ortho(-1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
    glm::mat4 bone = glm::translate(glm::vec3(0.0f, 0.4f, 0.0f));
    glm::vec3 p(0.0f);
    auto v = vertexVelocity(glm::vec3(bone * glm::vec4(p, 1.0f)), glm::mat4(1.0f), ortho, p, glm::mat4(1.0f), ortho);
    EXPECT_NEAR(0.0f, v.x, 1e-6f);
    EXPECT_NEAR(0.2f, v.y, 1e-6f);
}

TEST(VertexVelocity, previous_equal_to_current_with_camera_move_matches_camera_only_vector) {
    glm::mat4 ortho = glm::ortho(-1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
    glm::mat4 cur = ortho * glm::translate(glm::vec3(-0.2f, 0.0f, 0.0f));
    glm::vec3 p(0.0f, 0.0f, 0.0f);
    auto v = vertexVelocity(p, glm::mat4(1.0f), cur, p, glm::mat4(1.0f), ortho);
    EXPECT_NEAR(-0.1f, v.x, 1e-6f);
    EXPECT_NEAR(0.0f, v.y, 1e-6f);
}

TEST(VertexVelocity, behind_the_camera_gives_zero) {
    EXPECT_EQ(glm::vec2(0.0f), motionVector(glm::vec4(1.0f, 1.0f, 0.0f, -1.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)));
}
