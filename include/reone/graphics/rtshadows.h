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

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace reone {

namespace graphics {

class Mesh;
struct GlobalUniformsLight;

static constexpr int kMaxRtShadowLights = 4;

/** Candidate light considered for ray-traced dynamic shadow evaluation. */
struct RtLightCandidate {
    int lightIndex {-1};
    glm::vec3 position {0.0f};
    float radius {0.0f};
    float multiplier {0.0f};
    bool ambientOnly {false};
    bool directional {false};
    int dynamicType {0};
};

/** Selected dynamic point light for the current frame's RT shadow mask. */
struct RtSelectedLight {
    int lightIndex {-1};
    glm::vec3 position {0.0f};
    float radius {0.0f};
};

/**
 * Selects up to kMaxRtShadowLights dynamic point lights ranked by
 * (multiplier * radius) / max(1.0f, distance(position, cameraPos)),
 * breaking ties deterministically by ascending lightIndex.
 */
std::vector<RtSelectedLight> selectRtShadowLights(const std::vector<RtLightCandidate> &candidates, const glm::vec3 &cameraPos);

/** Candidates for the first \p count shader lights; candidate i is \p lights[i], so its index is the shader's light index. */
std::vector<RtLightCandidate> rtLightCandidates(const GlobalUniformsLight *lights, int count);

/** The shader light index per RT mask channel for the combine pass, -1 where a channel has no light. */
glm::vec4 rtShadowLightIndices(const std::vector<RtSelectedLight> &lights);

/** Static world/prop mesh instance reference for RT acceleration structures. */
struct RtStaticMeshRef {
    const Mesh *mesh {nullptr};
    glm::mat4 transform {1.0f};
    glm::vec3 baseColor {0.35f, 0.35f, 0.35f};
    glm::vec3 emissive {0.0f};
};

/** Deformed/dynamic mesh vertex and index payload for per-frame BLAS updates. */
struct RtDynamicMeshData {
    std::vector<glm::vec3> positions;
    std::vector<uint16_t> indices;
    glm::mat4 transform {1.0f};
    glm::vec3 baseColor {0.35f, 0.35f, 0.35f};
    glm::vec3 emissive {0.0f};
};

/** Per-frame settings for the shared DXR 1.1 selective reflection pass. */
struct RtReflectionParams {
    bool enabled {false};
    bool hasLitHistory {false};
    glm::vec3 cameraPos {0.0f};
    glm::vec3 worldAmbient {0.2f};
    glm::mat4 prevView {1.0f};
    glm::mat4 prevViewProj {1.0f};
};

/** Per-pass completion flags returned by RtShadows::evaluateFrame(). */
struct RtEvaluateResult {
    bool shadowsTraced {false};
    bool reflectionsTraced {false};
};

/**
 * Ray-traced dynamic point light shadows through D3D12 DXR 1.1 shared with OpenGL.
 *
 * Render thread only, with an active OpenGL context. Any initialization or runtime
 * failure disables RT shadows for the session with one warning log.
 */
class RtShadows {
public:
    static RtShadows &instance();

    /** Whether the DXR 1.1 backend can run here; the first call initializes it. */
    bool available();

    /** Why available() is false, for the user; empty while it is true. */
    const std::string &unavailableReason() const { return _reason; }

    /** Starts an RT shadow frame for \p scene at \p size. */
    bool beginFrame(const void *scene, const glm::ivec2 &size);

    /** Whether beginFrame ran for this frame at \p size and nothing has failed since. */
    bool frameActive(const glm::ivec2 &size) const { return _frame && _size == size && !_failed; }

    /** Binds shared GL inputs before scene depth/normal extraction. */
    void bindInputs(bool includeLitHistory = false);

    /** Evaluates the RT shadow mask and/or selective reflection pass for the current frame. */
    RtEvaluateResult evaluateFrame(const glm::mat4 &viewInv,
                                   const glm::mat4 &viewProjInv,
                                   uint32_t frameIndex,
                                   const std::vector<RtSelectedLight> &lights,
                                   const std::vector<RtStaticMeshRef> &staticMeshes,
                                   const std::vector<RtDynamicMeshData> &dynamicMeshes,
                                   const RtReflectionParams &reflections);

    /** Evaluates the RT shadow mask for the selected dynamic point lights. */
    bool evaluate(const glm::mat4 &viewInv,
                  const glm::mat4 &viewProjInv,
                  uint32_t frameIndex,
                  const std::vector<RtSelectedLight> &lights,
                  const std::vector<RtStaticMeshRef> &staticMeshes,
                  const std::vector<RtDynamicMeshData> &dynamicMeshes);

    /** GL texture handle containing the packed RT shadow mask, or 0 when inactive. */
    uint32_t shadowTextureGL() const;

    /** GL texture handle containing the RT reflection pass output, or 0 when inactive. */
    uint32_t reflectionTextureGL() const;

    void endFrame() { _frame = false; }

    /** The scene's content was replaced (an area load): the next beginFrame drops cached geometry. */
    void invalidateScene();

private:
    RtShadows() = default;

    struct Impl;
    Impl *_impl {nullptr};

    bool _started {false};
    bool _failed {false};
    bool _frame {false};
    std::string _reason;
    glm::ivec2 _size {0};

    void fail(const std::string &message);
    bool start();
    bool ensureSize(const glm::ivec2 &size);
};

} // namespace graphics

} // namespace reone
