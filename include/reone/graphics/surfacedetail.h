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
 * CPU mirrors of the modern-lighting surface terms in glsl/f_pbr_opaqmodel.glsl
 * (parallax occlusion mapping) and glsl/f_pbr_combine.glsl (skin wrap lighting).
 */

constexpr int kPomSteps = 8;
/** Relief depth in world units at parallax 1 (the world is in metres). */
constexpr float kPomDepth = 0.06f;
/** Floor on the view cosine so a grazing view cannot throw the offset across the texture. */
constexpr float kPomMinNdotV = 0.25f;

/** World-space depth of the height field: strength and the LOD fade both scale it, so 0 means no offset. */
inline float pomDepth(float parallax, float fade) {
    return kPomDepth * std::clamp(parallax, 0.0f, 1.0f) * std::clamp(fade, 0.0f, 1.0f);
}

/** Distance the view ray travels along the surface per unit of depth. */
inline float pomViewScale(float NdotV) {
    return 1.0f / std::max(NdotV, kPomMinNdotV);
}

/**
 * Marches a ray from the top of the height field (t = 0) to its floor (t = 1) in
 * kPomSteps steps, then interpolates the crossing inside the step that hit.
 * heightAt(t) is the height, 0 to 1, under the ray at t; the surface lies at
 * depth 1 - height. Returns the hit t, or 1 if the ray never meets the surface.
 */
template <class HeightAt>
inline float pomHit(HeightAt heightAt) {
    float prevT = 0.0f;
    float prevDiff = heightAt(0.0f) - 1.0f;
    for (int i = 1; i <= kPomSteps; ++i) {
        float t = static_cast<float>(i) / kPomSteps;
        float diff = t + heightAt(t) - 1.0f;
        if (diff >= 0.0f) {
            return prevT + (t - prevT) * (-prevDiff) / std::max(diff - prevDiff, 1e-6f);
        }
        prevT = t;
        prevDiff = diff;
    }
    return 1.0f;
}

/**
 * Wrap lighting for skin: the diffuse cosine reaches past the terminator by
 * w = subsurface / 2. cosine is the unclamped N.L; 0 subsurface is max(N.L, 0).
 */
inline float wrapLight(float cosine, float subsurface) {
    float w = 0.5f * std::clamp(subsurface, 0.0f, 1.0f);
    return std::clamp((cosine + w) / (1.0f + w), 0.0f, 1.0f);
}

} // namespace graphics

} // namespace reone
