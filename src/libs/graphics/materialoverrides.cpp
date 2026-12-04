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

#include "reone/graphics/materialoverrides.h"

#include <algorithm>
#include <cmath>

namespace reone {

namespace graphics {

namespace {

std::optional<float> clampFinite(std::optional<float> value, float minVal, float maxVal) {
    if (!value || !std::isfinite(*value)) {
        return std::nullopt;
    }
    return std::clamp(*value, minVal, maxVal);
}

} // namespace

void MaterialOverrides::clear() {
    _entries.clear();
}

std::string MaterialOverrides::normalizeKey(std::string_view textureName) {
    std::string key;
    key.reserve(textureName.size());
    for (char c : textureName) {
        if (c >= 'A' && c <= 'Z') {
            key.push_back(static_cast<char>(c - 'A' + 'a'));
        } else {
            key.push_back(c);
        }
    }
    const auto dot = key.find_last_of('.');
    const auto slash = key.find_last_of("/\\");
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
        key.erase(dot);
    }
    return key;
}

void MaterialOverrides::merge(std::string_view textureName, const MaterialOverride &entry) {
    auto key = normalizeKey(textureName);
    if (key.empty()) {
        return;
    }
    auto roughness = clampFinite(entry.roughness, 0.0f, 1.0f);
    auto metallic = clampFinite(entry.metallic, 0.0f, 1.0f);
    auto emissive = clampFinite(entry.emissive, 0.0f, kMaxEmissive);
    if (!roughness && !metallic && !emissive) {
        return;
    }
    MaterialOverride &dst = _entries[std::move(key)];
    if (roughness) {
        dst.roughness = roughness;
    }
    if (metallic) {
        dst.metallic = metallic;
    }
    if (emissive) {
        dst.emissive = emissive;
    }
}

std::optional<MaterialOverride> MaterialOverrides::find(std::string_view textureName) const {
    if (textureName.empty() || _entries.empty()) {
        return std::nullopt;
    }
    auto key = normalizeKey(textureName);
    if (key.empty()) {
        return std::nullopt;
    }
    auto it = _entries.find(key);
    if (it == _entries.end()) {
        return std::nullopt;
    }
    return it->second;
}

glm::vec4 MaterialOverrides::resolveUniform(std::string_view textureName) const {
    auto found = find(textureName);
    if (!found) {
        return glm::vec4(kNoOverride, kNoOverride, kNoOverride, 0.0f);
    }
    return glm::vec4(
        found->roughness ? std::clamp(*found->roughness, 0.0f, 1.0f) : kNoOverride,
        found->metallic ? std::clamp(*found->metallic, 0.0f, 1.0f) : kNoOverride,
        found->emissive ? std::clamp(*found->emissive, 0.0f, kMaxEmissive) : kNoOverride,
        0.0f);
}

} // namespace graphics

} // namespace reone
