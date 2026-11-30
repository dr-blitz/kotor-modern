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

#pragma once

#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace reone {

namespace graphics {

/** Phases of the sub-pixel jitter pattern; the DLAA minimum is 8. */
constexpr uint32_t kJitterPhases = 16;

/** Radical inverse of \p index (from 1) in \p base: the Halton sequence, in [0, 1). */
inline float halton(uint32_t index, uint32_t base) {
    float result = 0.0f;
    float fraction = 1.0f / static_cast<float>(base);
    while (index > 0) {
        result += fraction * static_cast<float>(index % base);
        index /= base;
        fraction /= static_cast<float>(base);
    }
    return result;
}

/** Sub-pixel jitter of a frame in pixels (+x right, +y down), Halton(2, 3), inside [-0.5, 0.5). */
inline glm::vec2 jitterPixels(uint32_t frame) {
    uint32_t index = frame % kJitterPhases + 1;
    return glm::vec2(halton(index, 2), halton(index, 3)) - 0.5f;
}

/** The clip space shift of an image moved by \p pixels (+y down) at \p size. */
inline glm::vec2 jitterNdc(const glm::vec2 &pixels, const glm::ivec2 &size) {
    return glm::vec2(2.0f * pixels.x / static_cast<float>(size.x), -2.0f * pixels.y / static_cast<float>(size.y));
}

/**
 * Projection that draws the image shifted by \p ndc (clip space units): x' = x + ndc * w.
 * The shift is applied to the clip position, so it holds at every depth. Shifting by the
 * negated amount takes the jitter off again.
 */
inline glm::mat4 jitterProjection(const glm::mat4 &projection, const glm::vec2 &ndc) {
    return glm::translate(glm::vec3(ndc, 0.0f)) * projection;
}

/**
 * Motion vector in the Streamline / DLSS convention from this engine's UV one: in pixels,
 * previous minus current, +y down. The engine's vector is current minus previous in UV units
 * with +y up. Mirrors glsl/f_pbr_dlaaprep.glsl.
 */
inline glm::vec2 streamlineMotionVector(const glm::vec2 &uvVelocity, const glm::ivec2 &size) {
    return glm::vec2(-uvVelocity.x * static_cast<float>(size.x), uvVelocity.y * static_cast<float>(size.y));
}

/**
 * OpenGL projection (view looks down -z, depth -1 to 1) as the D3D one Streamline expects:
 * view looks down +z and depth is 0 to 1, which is what a GL depth texture stores. Column
 * vector math: clip = result * viewPosition.
 */
inline glm::mat4 streamlineProjection(const glm::mat4 &glProjection) {
    static const glm::mat4 depthToZeroOne(
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.5f, 0.0f,
        0.0f, 0.0f, 0.5f, 1.0f);
    return depthToZeroOne * glProjection * glm::scale(glm::vec3(1.0f, 1.0f, -1.0f));
}

} // namespace graphics

} // namespace reone
