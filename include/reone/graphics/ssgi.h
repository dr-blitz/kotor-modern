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

#include <cmath>

#include <glm/glm.hpp>

namespace reone {

namespace graphics {

/** Margin in UV units that keeps history taps off the border texels. */
constexpr float kGIHistoryMargin = 0.002f;

/**
 * Where the previous frame saw the surface that is at \p uv now, given its
 * camera-only \p velocity (see reprojectVelocity). False where the point was
 * off screen or the vector is not finite: that tap contributes no bounce
 * light. Mirrors glsl/f_pbr_ssgi.glsl.
 */
inline bool reprojectGIHistory(glm::vec2 uv, glm::vec2 velocity, glm::vec2 &prevUv) {
    prevUv = uv - velocity;
    if (!std::isfinite(prevUv.x) || !std::isfinite(prevUv.y)) {
        return false;
    }
    return prevUv.x > kGIHistoryMargin && prevUv.x < 1.0f - kGIHistoryMargin &&
           prevUv.y > kGIHistoryMargin && prevUv.y < 1.0f - kGIHistoryMargin;
}

/** Contact shadows fade out towards the screen border, where the depth buffer stops knowing what hides there. Mirrors glsl/i_contactshadow.glsl. */
inline float contactShadowEdgeFade(glm::vec2 uv) {
    glm::vec2 edge = glm::min(uv, 1.0f - uv);
    float m = glm::min(edge.x, edge.y);
    return glm::clamp(m / 0.05f, 0.0f, 1.0f);
}

} // namespace graphics

} // namespace reone
