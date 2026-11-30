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

#include <glm/glm.hpp>

namespace reone {

namespace graphics {

struct MaterialGuess {
    float roughness {0.9f};
    float metallic {0.0f};
};

/**
 * Infers PBR material parameters for KOTOR textures that carry none. diffuse is
 * the authored (gamma encoded) texture sample. On environment-mapped surfaces
 * the diffuse alpha is the reflection mask (reflectivity is 1 - alpha), so a
 * more reflective texel is smoother, and a grey one may be partly metallic.
 * Everything else is a matte dielectric. Mirrors glsl/i_material.glsl.
 */
inline MaterialGuess guessMaterial(glm::vec4 diffuse, bool envmapped, bool bumpyShiny) {
    if (envmapped) {
        float reflectivity = std::clamp(1.0f - diffuse.a, 0.0f, 1.0f);
        float mx = std::max(diffuse.r, std::max(diffuse.g, diffuse.b));
        float mn = std::min(diffuse.r, std::min(diffuse.g, diffuse.b));
        float saturation = mx > 0.0f ? (mx - mn) / mx : 0.0f;
        return {0.9f + (0.12f - 0.9f) * reflectivity, 0.6f * reflectivity * (1.0f - saturation)};
    }
    if (bumpyShiny) {
        return {0.45f, 0.0f};
    }
    return {0.9f - 0.15f * glm::dot(glm::vec3(diffuse), glm::vec3(0.299f, 0.587f, 0.114f)), 0.0f};
}

} // namespace graphics

} // namespace reone
