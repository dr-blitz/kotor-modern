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

#include "reone/graphics/rtshadows.h"

#include <algorithm>
#include <cmath>

namespace reone {

namespace graphics {

namespace {

bool isFiniteVec3(const glm::vec3 &v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

struct RankedRtLight {
    RtSelectedLight light;
    float score {0.0f};
};

} // namespace

std::vector<RtSelectedLight> selectRtShadowLights(const std::vector<RtLightCandidate> &candidates, const glm::vec3 &cameraPos) {
    if (!isFiniteVec3(cameraPos)) {
        return {};
    }

    std::vector<RankedRtLight> ranked;
    ranked.reserve(candidates.size());

    for (const auto &candidate : candidates) {
        if (candidate.lightIndex < 0 ||
            candidate.ambientOnly ||
            candidate.directional ||
            candidate.dynamicType == 0 ||
            !isFiniteVec3(candidate.position) ||
            !std::isfinite(candidate.radius) ||
            !std::isfinite(candidate.multiplier) ||
            candidate.radius <= 0.0f ||
            candidate.multiplier <= 0.0f) {
            continue;
        }

        const float distance = glm::distance(candidate.position, cameraPos);
        const float score = (candidate.multiplier * candidate.radius) / std::max(1.0f, distance);
        if (std::isnan(score)) {
            continue;
        }

        ranked.push_back(RankedRtLight {
            RtSelectedLight {candidate.lightIndex, candidate.position, candidate.radius},
            score});
    }

    std::sort(ranked.begin(), ranked.end(), [](const RankedRtLight &a, const RankedRtLight &b) {
        if (a.score != b.score) {
            return a.score > b.score;
        }
        return a.light.lightIndex < b.light.lightIndex;
    });

    const std::size_t count = std::min(ranked.size(), static_cast<std::size_t>(kMaxRtShadowLights));
    std::vector<RtSelectedLight> selected;
    selected.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        selected.push_back(ranked[i].light);
    }
    return selected;
}

struct RtShadows::Impl {};

RtShadows &RtShadows::instance() {
    // Never destroyed: the D3D12 device and RT resources are left to process exit,
    // matching Dlaa::instance().
    static RtShadows *instance = new RtShadows();
    return *instance;
}

bool RtShadows::available() {
    if (!_started) {
        _started = true;
        _failed = true;
        _reason = "DXR 1.1 backend not yet initialized";
    }
    return !_failed;
}

bool RtShadows::beginFrame(const void *, const glm::ivec2 &) {
    _frame = false;
    return false;
}

void RtShadows::bindInputs() {
}

bool RtShadows::evaluate(const glm::mat4 &,
                         const glm::mat4 &,
                         uint32_t,
                         const std::vector<RtSelectedLight> &,
                         const std::vector<RtStaticMeshRef> &,
                         const std::vector<RtDynamicMeshData> &) {
    return false;
}

uint32_t RtShadows::shadowTextureGL() const {
    return 0;
}

} // namespace graphics

} // namespace reone
