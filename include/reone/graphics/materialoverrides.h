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

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include <glm/glm.hpp>

namespace reone {

namespace graphics {

struct MaterialOverride {
    std::optional<float> roughness;
    std::optional<float> metallic;
    std::optional<float> emissive;
};

/**
 * Per-texture PBR material parameter overrides (roughness, metallic, emissive).
 * Texture keys are normalized to lowercase ASCII with any file extension stripped.
 */
class MaterialOverrides {
public:
    static constexpr float kNoOverride = -1.0f;
    static constexpr float kMaxEmissive = 16.0f;

    void clear();
    bool empty() const { return _entries.empty(); }
    std::size_t size() const { return _entries.size(); }

    /**
     * Merges any set, finite fields of \p entry into the override for \p textureName,
     * clamping roughness and metallic to [0, 1] and emissive to [0, 16].
     * Unset fields preserve previously merged values for the same key.
     */
    void merge(std::string_view textureName, const MaterialOverride &entry);

    std::optional<MaterialOverride> find(std::string_view textureName) const;

    /**
     * Returns (roughnessOrMinus1, metallicOrMinus1, emissiveOrMinus1, 0.0f) for
     * upload to LocalUniforms::materialOverride.
     */
    glm::vec4 resolveUniform(std::string_view textureName) const;

    static std::string normalizeKey(std::string_view textureName);

private:
    std::unordered_map<std::string, MaterialOverride> _entries;
};

} // namespace graphics

} // namespace reone
