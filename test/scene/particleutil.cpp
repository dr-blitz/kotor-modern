/*
 * Copyright (c) 2026 The reone project contributors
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

#include "reone/scene/particleutil.h"

using namespace reone::scene;

TEST(ParticleUtil, should_transform_motion_blur_velocity_to_world_space) {
    // The tar_m05aa waterfall emitters rotate local +Z to world -Z.
    auto emitterTransform = glm::rotate(glm::pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));

    auto basis = particleutil::buildMotionBlurBasis(
        emitterTransform,
        glm::vec3(0.0f, 0.0f, 10.0f),
        glm::vec3(0.0f, 1.0f, 0.0f),
        glm::vec3(1.0f, 0.0f, 0.0f),
        glm::vec3(0.0f, 0.0f, 1.0f),
        1.0f,
        1.0f);

    EXPECT_NEAR(1.0f, basis.right.x, 1e-5f);
    EXPECT_NEAR(0.0f, basis.right.y, 1e-5f);
    EXPECT_NEAR(0.0f, basis.right.z, 1e-5f);
    EXPECT_NEAR(0.0f, basis.up.x, 1e-5f);
    EXPECT_NEAR(0.0f, basis.up.y, 1e-5f);
    EXPECT_NEAR(-1.0f, basis.up.z, 1e-5f);
    EXPECT_NEAR(3.5f, basis.lengthScale, 1e-5f);
}

TEST(ParticleUtil, should_add_motion_trail_length_in_world_units) {
    auto ion = particleutil::buildMotionBlurBasis(
        glm::mat4(1.0f),
        glm::vec3(0.0f, 0.0f, 15.0f),
        glm::vec3(0.0f, 1.0f, 0.0f),
        glm::vec3(1.0f, 0.0f, 0.0f),
        glm::vec3(0.0f, 1.0f, 0.0f),
        3.0f,
        1.0f);
    auto thermal = particleutil::buildMotionBlurBasis(
        glm::mat4(1.0f),
        glm::vec3(0.0f, 0.0f, 20.0f),
        glm::vec3(0.0f, 1.0f, 0.0f),
        glm::vec3(1.0f, 0.0f, 0.0f),
        glm::vec3(0.0f, 1.0f, 0.0f),
        4.0f,
        1.0f);

    EXPECT_NEAR(6.75f, 3.0f * ion.lengthScale, 1e-5f);
    EXPECT_NEAR(9.0f, 4.0f * thermal.lengthScale, 1e-5f);
}

TEST(ParticleUtil, should_fall_back_to_camera_axes_without_motion) {
    auto basis = particleutil::buildMotionBlurBasis(
        glm::mat4(1.0f),
        glm::vec3(0.0f),
        glm::vec3(0.0f, 0.0f, 1.0f),
        glm::vec3(1.0f, 0.0f, 0.0f),
        glm::vec3(0.0f, 1.0f, 0.0f),
        3.0f,
        1.0f);

    EXPECT_EQ(glm::vec3(1.0f, 0.0f, 0.0f), basis.right);
    EXPECT_EQ(glm::vec3(0.0f, 1.0f, 0.0f), basis.up);
    EXPECT_EQ(1.0f, basis.lengthScale);
}

TEST(ParticleUtil, should_fall_back_to_camera_axes_for_camera_depth_motion) {
    auto basis = particleutil::buildMotionBlurBasis(
        glm::mat4(1.0f),
        glm::vec3(0.0f, 0.0f, 10.0f),
        glm::vec3(0.0f, 0.0f, 1.0f),
        glm::vec3(1.0f, 0.0f, 0.0f),
        glm::vec3(0.0f, 1.0f, 0.0f),
        1.0f,
        10.0f);

    EXPECT_EQ(glm::vec3(1.0f, 0.0f, 0.0f), basis.right);
    EXPECT_EQ(glm::vec3(0.0f, 1.0f, 0.0f), basis.up);
    EXPECT_EQ(1.0f, basis.lengthScale);
}

TEST(ParticleUtil, soft_particle_fade_vanishes_at_intersection_and_ramps_to_one) {
    static constexpr float kNear = 0.25f;
    static constexpr float kFar = 2500.0f;
    // Depth corresponding to linear eye-space Z = z.
    auto depthForZ = [](float z) {
        return (kNear * kFar / z - kFar) / (kNear - kFar);
    };

    const float pDepth = depthForZ(10.0f);
    EXPECT_FLOAT_EQ(0.0f, particleutil::computeSoftParticleFade(pDepth, pDepth, kNear, kFar));
    EXPECT_FLOAT_EQ(0.0f, particleutil::computeSoftParticleFade(pDepth, depthForZ(9.5f), kNear, kFar));

    const float midFade = particleutil::computeSoftParticleFade(pDepth, depthForZ(10.25f), kNear, kFar);
    EXPECT_GT(midFade, 0.0f);
    EXPECT_LT(midFade, 1.0f);

    EXPECT_FLOAT_EQ(1.0f, particleutil::computeSoftParticleFade(pDepth, depthForZ(10.6f), kNear, kFar));
    EXPECT_FLOAT_EQ(1.0f, particleutil::computeSoftParticleFade(pDepth, 1.0f, kNear, kFar));
    EXPECT_FLOAT_EQ(1.0f, particleutil::computeSoftParticleFade(pDepth, 0.99999f, kNear, kFar));
}

TEST(ParticleUtil, rain_particles_stay_bounded_and_vertical) {
    particleutil::RainParticleConfig config;
    config.count = 64;
    config.radius = 10.0f;
    config.halfHeight = 5.0f;
    config.forwardOffset = 4.0f;

    const glm::vec3 camPos(12.0f, -8.0f, 3.0f);
    const glm::vec3 camFwd(0.0f, 1.0f, 0.0f);
    const glm::vec3 camRight(1.0f, 0.0f, 0.0f);
    const glm::vec3 center = camPos + camFwd * config.forwardOffset;

    const auto dropsT0 = particleutil::buildRainParticles(camPos, camFwd, camRight, 0.0f, config);
    const auto dropsT1 = particleutil::buildRainParticles(camPos, camFwd, camRight, 0.1f, config);
    ASSERT_EQ(64u, dropsT0.size());
    ASSERT_EQ(64u, dropsT1.size());

    for (size_t i = 0; i < dropsT0.size(); ++i) {
        const auto &d = dropsT0[i];
        EXPECT_GE(d.position.x, center.x - config.radius);
        EXPECT_LE(d.position.x, center.x + config.radius);
        EXPECT_GE(d.position.y, center.y - config.radius);
        EXPECT_LE(d.position.y, center.y + config.radius);
        EXPECT_GE(d.position.z, center.z - config.halfHeight);
        EXPECT_LE(d.position.z, center.z + config.halfHeight);
        EXPECT_GT(d.up.z, 0.99f);
        EXPECT_NEAR(0.0f, glm::dot(d.up, d.right), 1e-4f);
        EXPECT_NEAR(1.0f, glm::length(d.right), 1e-4f);
        EXPECT_NE(dropsT0[i].position, dropsT1[i].position);
    }

    config.count = 0;
    EXPECT_TRUE(particleutil::buildRainParticles(camPos, camFwd, camRight, 0.0f, config).empty());
}
