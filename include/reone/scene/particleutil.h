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

#pragma once

#include <algorithm>
#include <vector>

#include "glm/glm.hpp"
#include "reone/scene/render/pass.h"

namespace reone {

namespace scene {

namespace particleutil {

inline constexpr float kSoftParticleFadeMeters = 0.5f;

inline float linearizeDepth(float depth, float clipNear, float clipFar) {
    return (clipNear * clipFar) / ((clipNear - clipFar) * depth + clipFar);
}

/**
 * Computes the soft-particle depth fade in [0, 1] near opaque geometry.
 * Returns 1 at the far plane, 0 at intersection or behind geometry, and
 * smoothly ramps to 1 over fadeDistance metres. Mirrors glsl/f_oit_particles.glsl.
 */
inline float computeSoftParticleFade(float particleDepth,
                                     float sceneDepth,
                                     float clipNear,
                                     float clipFar,
                                     float fadeDistance = kSoftParticleFadeMeters) {
    if (sceneDepth >= 0.99999f || fadeDistance <= 0.0f) {
        return 1.0f;
    }
    const float particleZ = linearizeDepth(particleDepth, clipNear, clipFar);
    const float sceneZ = linearizeDepth(sceneDepth, clipNear, clipFar);
    if (sceneZ < particleZ) {
        return 0.0f;
    }
    const float t = std::clamp((sceneZ - particleZ) / fadeDistance, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

struct MotionBlurBasis {
    glm::vec3 right {0.0f};
    glm::vec3 up {0.0f};
    float lengthScale {1.0f};
};

MotionBlurBasis buildMotionBlurBasis(
    const glm::mat4 &emitterTransform,
    const glm::vec3 &localVelocity,
    const glm::vec3 &toCamera,
    const glm::vec3 &cameraRight,
    const glm::vec3 &cameraUp,
    float particleLength,
    float blurLength);

struct RainParticleConfig {
    int count {128};
    float radius {12.0f};
    float halfHeight {7.0f};
    float forwardOffset {6.0f};
    float fallSpeedMin {13.0f};
    float fallSpeedMax {18.0f};
    float streakLength {0.55f};
    float streakWidth {0.018f};
    float alpha {0.28f};
};

/**
 * Generates world-anchored vertical rain streak particles wrapped around the
 * camera view volume for lightweight modern-weather rendering.
 */
std::vector<ParticleInstance> buildRainParticles(
    const glm::vec3 &cameraPosition,
    const glm::vec3 &cameraForward,
    const glm::vec3 &cameraRight,
    float timeSeconds,
    const RainParticleConfig &config = RainParticleConfig {});

} // namespace particleutil

} // namespace scene

} // namespace reone
