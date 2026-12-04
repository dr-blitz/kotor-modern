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

#include "reone/resource/materialoverrides.h"

#include <cmath>
#include <cstdint>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>

#include <boost/json.hpp>

#include "reone/graphics/materialoverrides.h"
#include "reone/system/logutil.h"

namespace reone {

namespace resource {

namespace {

namespace fs = std::filesystem;

constexpr std::uintmax_t kMaxMaterialsFileSize = 16u * 1024u * 1024u;

std::optional<float> parseOptionalFloat(
    const boost::json::object &obj,
    const char *field,
    std::string_view textureKey,
    std::string_view sourceLabel) {
    const boost::json::value *val = obj.if_contains(field);
    if (!val) {
        return std::nullopt;
    }
    double numeric = 0.0;
    if (val->is_double()) {
        numeric = val->as_double();
    } else if (val->is_int64()) {
        numeric = static_cast<double>(val->as_int64());
    } else if (val->is_uint64()) {
        numeric = static_cast<double>(val->as_uint64());
    } else {
        warn(std::string(sourceLabel) + ": ignoring non-numeric '" + field +
             "' for texture '" + std::string(textureKey) + "'");
        return std::nullopt;
    }
    const float result = static_cast<float>(numeric);
    if (!std::isfinite(result)) {
        warn(std::string(sourceLabel) + ": ignoring non-finite '" + field +
             "' for texture '" + std::string(textureKey) + "'");
        return std::nullopt;
    }
    return result;
}

bool mergeJsonImpl(
    graphics::MaterialOverrides &overrides,
    std::string_view jsonText,
    std::string_view sourceLabel) {
    boost::json::value document;
    try {
        document = boost::json::parse(boost::json::string_view(jsonText.data(), jsonText.size()));
    } catch (const boost::system::system_error &e) {
        warn(std::string(sourceLabel) + ": invalid JSON (" + e.what() + ")");
        return false;
    }
    if (!document.is_object()) {
        warn(std::string(sourceLabel) + ": expected JSON object root");
        return false;
    }
    const boost::json::value *materialsVal = document.as_object().if_contains("materials");
    if (!materialsVal || !materialsVal->is_object()) {
        warn(std::string(sourceLabel) + ": missing or non-object 'materials' field");
        return false;
    }
    for (const auto &kv : materialsVal->as_object()) {
        const std::string_view key(kv.key().data(), kv.key().size());
        if (!kv.value().is_object()) {
            warn(std::string(sourceLabel) + ": ignoring non-object entry for '" + std::string(key) + "'");
            continue;
        }
        const boost::json::object &obj = kv.value().as_object();
        graphics::MaterialOverride entry;
        entry.roughness = parseOptionalFloat(obj, "roughness", key, sourceLabel);
        entry.metallic = parseOptionalFloat(obj, "metallic", key, sourceLabel);
        entry.emissive = parseOptionalFloat(obj, "emissive", key, sourceLabel);
        overrides.merge(key, entry);
    }
    return true;
}

} // namespace

bool mergeMaterialOverridesFromJson(graphics::MaterialOverrides &overrides, std::string_view jsonText) {
    return mergeJsonImpl(overrides, jsonText, "materials.json");
}

bool mergeMaterialOverridesFromFile(graphics::MaterialOverrides &overrides, const fs::path &path) {
    std::error_code error;
    if (!fs::is_regular_file(path, error)) {
        return false;
    }
    const auto size = fs::file_size(path, error);
    if (error || size > kMaxMaterialsFileSize) {
        warn("Skipping unreadable or oversized materials file: " + path.string());
        return false;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        warn("Failed to open materials file: " + path.string());
        return false;
    }
    std::string text(static_cast<std::size_t>(size), '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!in) {
        warn("Failed to read materials file: " + path.string());
        return false;
    }
    return mergeJsonImpl(overrides, text, path.string());
}

} // namespace resource

} // namespace reone
