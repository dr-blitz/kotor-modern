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

#include "reone/scene/particleutil.h"

#include <cmath>
#include <cstdint>

namespace reone {

namespace scene {

namespace particleutil {

static constexpr float kMinVectorLength = 1e-6f;
static constexpr float kMotionBlurTrailTime = 0.25f;

MotionBlurBasis buildMotionBlurBasis(
    const glm::mat4 &emitterTransform,
    const glm::vec3 &localVelocity,
    const glm::vec3 &toCamera,
    const glm::vec3 &cameraRight,
    const glm::vec3 &cameraUp,
    float particleLength,
    float blurLength) {

    glm::vec3 worldVelocity(emitterTransform * glm::vec4(localVelocity, 0.0f));
    float speed = glm::length(worldVelocity);
    if (speed <= kMinVectorLength || particleLength <= kMinVectorLength) {
        return {cameraRight, cameraUp, 1.0f};
    }

    glm::vec3 up(worldVelocity / speed);
    glm::vec3 right(glm::cross(up, toCamera));
    float rightLength = glm::length(right);
    if (rightLength <= kMinVectorLength) {
        return {cameraRight, cameraUp, 1.0f};
    }
    right /= rightLength;

    float trailLength = kMotionBlurTrailTime * speed * glm::max(blurLength, 0.0f);
    return {right, up, 1.0f + trailLength / particleLength};
}

namespace {

float hashRainUnit(uint32_t x) {
    x = (x ^ 61u) ^ (x >> 16);
    x *= 9u;
    x ^= x >> 4;
    x *= 0x27d4eb2du;
    x ^= x >> 15;
    return static_cast<float>(x & 0x00ffffffu) / static_cast<float>(0x01000000u);
}

float wrapRainAxis(float worldCoord, float centerCoord, float halfExtent) {
    if (halfExtent <= 0.0f) {
        return centerCoord;
    }
    const float span = 2.0f * halfExtent;
    const float rel = worldCoord - (centerCoord - halfExtent);
    const float wrapped = rel - std::floor(rel / span) * span;
    return (centerCoord - halfExtent) + wrapped;
}

} // namespace

std::vector<ParticleInstance> buildRainParticles(
    const glm::vec3 &cameraPosition,
    const glm::vec3 &cameraForward,
    const glm::vec3 &cameraRight,
    float timeSeconds,
    const RainParticleConfig &config) {

    std::vector<ParticleInstance> particles;
    if (config.count <= 0 || config.radius <= 0.0f || config.halfHeight <= 0.0f) {
        return particles;
    }
    particles.reserve(static_cast<size_t>(config.count));

    const glm::vec3 center = cameraPosition + cameraForward * config.forwardOffset;
    const glm::vec3 fallDir = glm::normalize(glm::vec3(0.06f, 0.03f, -1.0f));
    const glm::vec3 up = -fallDir;
    const float spanXY = 2.0f * config.radius;
    const float spanZ = 2.0f * config.halfHeight;

    for (int i = 0; i < config.count; ++i) {
        const uint32_t seed = static_cast<uint32_t>(i);
        const float hx = hashRainUnit(seed * 4u + 0u);
        const float hy = hashRainUnit(seed * 4u + 1u);
        const float hz = hashRainUnit(seed * 4u + 2u);
        const float hs = hashRainUnit(seed * 4u + 3u);

        const float speed = glm::mix(config.fallSpeedMin, config.fallSpeedMax, hs);
        const float x = wrapRainAxis(hx * spanXY + fallDir.x * speed * timeSeconds, center.x, config.radius);
        const float y = wrapRainAxis(hy * spanXY + fallDir.y * speed * timeSeconds, center.y, config.radius);
        const float z = wrapRainAxis(hz * spanZ + fallDir.z * speed * timeSeconds, center.z, config.halfHeight);

        ParticleInstance drop;
        drop.frame = 0;
        drop.position = glm::vec3(x, y, z);
        drop.size = glm::vec2(config.streakWidth, config.streakLength * (0.85f + 0.3f * hs));
        drop.color = glm::vec4(0.76f, 0.84f, 0.95f, config.alpha);

        const glm::vec3 toCamera = cameraPosition - drop.position;
        const glm::vec3 right = glm::cross(up, toCamera);
        const float rightLen = glm::length(right);
        drop.right = rightLen > kMinVectorLength ? (right / rightLen) : cameraRight;
        drop.up = up;
        particles.push_back(drop);
    }

    return particles;
}

} // namespace particleutil

} // namespace scene

} // namespace reone
