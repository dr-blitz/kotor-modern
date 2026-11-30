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

#include <glm/glm.hpp>

namespace reone {

namespace graphics {

/**
 * Camera-only motion of a pixel, in UV units (+y up): where the point seen at
 * \p uv with \p depth (both 0 to 1) is now, minus where it was in the previous
 * frame. Mirrors glsl/f_pbr_velocity.glsl.
 */
inline glm::vec2 reprojectVelocity(glm::vec2 uv, float depth, const glm::mat4 &invViewProj, const glm::mat4 &prevViewProj) {
    glm::vec4 world = invViewProj * glm::vec4(uv * 2.0f - 1.0f, depth * 2.0f - 1.0f, 1.0f);
    world /= world.w;
    glm::vec4 prev = prevViewProj * world;
    return uv - (glm::vec2(prev) / prev.w * 0.5f + 0.5f);
}

/**
 * Motion of a surface point in UV units (+y up): the current clip position
 * minus the previous frame's. Zero when the point is behind the camera in
 * either frame. Mirrors motionVector in glsl/i_velocity.glsl.
 */
inline glm::vec2 motionVector(const glm::vec4 &clip, const glm::vec4 &prevClip) {
    if (clip.w <= 0.0f || prevClip.w <= 0.0f) {
        return glm::vec2(0.0f);
    }
    return (glm::vec2(clip) / clip.w - glm::vec2(prevClip) / prevClip.w) * 0.5f;
}

/**
 * Motion of a model-space vertex given this frame's and the previous frame's
 * model matrix, with the vertex already skinned by each frame's own bone
 * palette (\p pos, \p prevPos). Mirrors the vertex path of glsl/v_model.glsl.
 */
inline glm::vec2 vertexVelocity(const glm::vec3 &pos, const glm::mat4 &model, const glm::mat4 &viewProj,
                                const glm::vec3 &prevPos, const glm::mat4 &prevModel, const glm::mat4 &prevViewProj) {
    return motionVector(viewProj * model * glm::vec4(pos, 1.0f), prevViewProj * prevModel * glm::vec4(prevPos, 1.0f));
}

} // namespace graphics

} // namespace reone
