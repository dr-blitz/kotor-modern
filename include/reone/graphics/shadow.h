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

namespace reone {

namespace graphics {

/**
 * Width of the penumbra cast by a light of the given size on a receiver at
 * distance receiverDepth from the light, behind a blocker at blockerDepth.
 * Zero at contact, growing with the gap between them. Mirrors
 * glsl/i_shadowmap.glsl.
 */
inline float penumbraWidth(float receiverDepth, float blockerDepth, float lightSize) {
    return lightSize * std::max(0.0f, receiverDepth - blockerDepth) / std::max(blockerDepth, 1e-4f);
}

/**
 * Weight of the next cascade for a fragment at viewDepth within the cascade
 * ending at far: 0 until the last blendFraction of the cascade, then a
 * smooth rise to 1 at far. Mirrors glsl/i_shadowmap.glsl.
 */
inline float cascadeBlendWeight(float viewDepth, float prevFar, float far, float blendFraction) {
    float start = far - blendFraction * (far - prevFar);
    float t = std::clamp((viewDepth - start) / std::max(far - start, 1e-4f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace graphics

} // namespace reone
