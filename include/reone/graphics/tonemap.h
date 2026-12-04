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

#pragma once

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

namespace reone {

namespace graphics {

/**
 * Computes the next clamped auto-exposure EV from the scene's average linear luminance.
 * Converts key / avgLuminance to EV, adds biasEv, clamps to [minEv, maxEv], and adapts
 * exponentially from previousEv. When deltaTime <= 0, snaps immediately to the target EV.
 * Mirrors glsl/f_pbr_adapt.glsl.
 */
inline float computeClampedAutoExposureEv(float avgLuminance,
                                          float previousEv,
                                          float deltaTime,
                                          float minEv = -0.8f,
                                          float maxEv = 1.2f,
                                          float key = 0.18f,
                                          float speed = 2.0f,
                                          float biasEv = 0.0f) {
    if (minEv > maxEv) {
        std::swap(minEv, maxEv);
    }
    const float safePrev = std::isfinite(previousEv)
                               ? std::clamp(previousEv, minEv, maxEv)
                               : std::clamp(0.0f, minEv, maxEv);
    if (!std::isfinite(avgLuminance)) {
        return safePrev;
    }
    const float safeKey = (std::isfinite(key) && key > 0.0f) ? key : 0.18f;
    const float safeBias = std::isfinite(biasEv) ? biasEv : 0.0f;
    const float safeLuma = std::max(avgLuminance, 1e-4f);
    const float targetEv = std::clamp(std::log2(safeKey / safeLuma) + safeBias, minEv, maxEv);
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return targetEv;
    }
    const float safeSpeed = (std::isfinite(speed) && speed > 0.0f) ? speed : 0.0f;
    const float alpha = 1.0f - std::exp(-deltaTime * safeSpeed);
    return std::clamp(safePrev + (targetEv - safePrev) * alpha, minEv, maxEv);
}

/**
 * Maps linear scene radiance to linear display values in 0 to 1 with the
 * ACES fitted curve (Narkowicz). The exposure is in EV and the 0.8 input
 * scale puts middle grey (0.18) back near 0.18. The caller applies gamma.
 * Mirrors glsl/f_pbr_tonemap.glsl.
 */
inline glm::vec3 tonemap(glm::vec3 linear, float exposureEv) {
    glm::vec3 x = glm::max(linear, glm::vec3(0.0f)) * std::exp2(exposureEv) * 0.8f;
    glm::vec3 mapped = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
    return glm::clamp(mapped, 0.0f, 1.0f);
}

} // namespace graphics

} // namespace reone
