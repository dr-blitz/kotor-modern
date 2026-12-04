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

#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include <glm/glm.hpp>

namespace reone {

namespace graphics {

constexpr float kDefaultTaaVarianceGamma = 1.15f;
constexpr float kDefaultTaaCutDistance = 2.0f;
constexpr float kDefaultTaaCutForwardDot = 0.85f;

/**
 * Converts linear RGB to reversible YCoCg colour space for variance clipping.
 * Mirrors rgbToYCoCg in glsl/f_pbr_taa.glsl.
 */
inline glm::vec3 rgbToYCoCg(const glm::vec3 &rgb) {
    float y = 0.25f * rgb.r + 0.50f * rgb.g + 0.25f * rgb.b;
    float co = 0.50f * rgb.r - 0.50f * rgb.b;
    float cg = -0.25f * rgb.r + 0.50f * rgb.g - 0.25f * rgb.b;
    return glm::vec3(y, co, cg);
}

/**
 * Converts YCoCg back to linear RGB. Mirrors yCoCgToRgb in glsl/f_pbr_taa.glsl.
 */
inline glm::vec3 yCoCgToRgb(const glm::vec3 &ycocg) {
    float tmp = ycocg.x - ycocg.z;
    return glm::vec3(tmp + ycocg.y, ycocg.x + ycocg.z, tmp - ycocg.y);
}

/**
 * Clamps a reprojected HDR history sample against the 3x3 current-frame
 * neighbourhood using variance clipping in YCoCg space, returning linear RGB
 * clamped to non-negative radiance. Mirrors glsl/f_pbr_taa.glsl.
 */
inline glm::vec3 varianceClipYCoCg(const std::array<glm::vec3, 9> &neighborhoodRgb,
                                     const glm::vec3 &historyRgb,
                                     float gamma = kDefaultTaaVarianceGamma) {
    glm::vec3 m1(0.0f);
    glm::vec3 m2(0.0f);
    for (const auto &sample : neighborhoodRgb) {
        glm::vec3 safeSample = glm::max(sample, glm::vec3(0.0f));
        glm::vec3 ycocg = rgbToYCoCg(safeSample);
        m1 += ycocg;
        m2 += ycocg * ycocg;
    }
    glm::vec3 mu = m1 / 9.0f;
    glm::vec3 sigma = glm::sqrt(glm::max(m2 / 9.0f - mu * mu, glm::vec3(0.0f)));
    float safeGamma = std::isfinite(gamma) ? std::max(0.0f, gamma) : kDefaultTaaVarianceGamma;
    glm::vec3 boxMin = mu - safeGamma * sigma;
    glm::vec3 boxMax = mu + safeGamma * sigma;

    glm::vec3 histYCoCg = rgbToYCoCg(glm::max(historyRgb, glm::vec3(0.0f)));
    glm::vec3 clippedYCoCg = glm::clamp(histYCoCg, boxMin, boxMax);
    return glm::max(yCoCgToRgb(clippedYCoCg), glm::vec3(0.0f));
}

/**
 * Detects a camera cut (teleport, dialog shot switch, area load) between two
 * consecutive frames so temporal history can be reset cleanly.
 */
inline bool isCameraCut(const glm::vec3 &prevPos,
                        const glm::vec3 &currPos,
                        const glm::vec3 &prevForward,
                        const glm::vec3 &currForward,
                        float maxDistance = kDefaultTaaCutDistance,
                        float minForwardDot = kDefaultTaaCutForwardDot) {
    auto isFiniteVec = [](const glm::vec3 &v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    if (!isFiniteVec(prevPos) || !isFiniteVec(currPos) ||
        !isFiniteVec(prevForward) || !isFiniteVec(currForward)) {
        return true;
    }
    glm::vec3 delta = currPos - prevPos;
    if (glm::dot(delta, delta) > maxDistance * maxDistance) {
        return true;
    }
    float prevLen2 = glm::dot(prevForward, prevForward);
    float currLen2 = glm::dot(currForward, currForward);
    if (prevLen2 <= 1e-12f || currLen2 <= 1e-12f) {
        return true;
    }
    float forwardDot = glm::dot(prevForward / std::sqrt(prevLen2), currForward / std::sqrt(currLen2));
    return forwardDot < minForwardDot;
}

} // namespace graphics

} // namespace reone
