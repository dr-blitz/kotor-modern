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

#include "reone/game/outfit.h"

#include <fstream>
#include <iterator>
#include <system_error>

#include <boost/json.hpp>

#include "reone/system/logutil.h"

namespace reone {

namespace game {

namespace {

/** The layout of the sidecar; a later one may add keys, which a reader ignores. */
constexpr int kOutfitFileVersion = 1;

int readInt(const boost::json::object &entry, const char *key, int fallback) {
    const boost::json::value *value = entry.if_contains(key);
    if (!value) {
        return fallback;
    }
    if (value->is_int64()) {
        return static_cast<int>(value->as_int64());
    }
    if (value->is_uint64()) {
        return static_cast<int>(value->as_uint64());
    }
    return fallback;
}

bool readBool(const boost::json::object &entry, const char *key, bool fallback) {
    const boost::json::value *value = entry.if_contains(key);
    return value && value->is_bool() ? value->as_bool() : fallback;
}

std::string readString(const boost::json::object &entry, const char *key) {
    const boost::json::value *value = entry.if_contains(key);
    return value && value->is_string() ? std::string(value->as_string()) : std::string();
}

} // namespace

OutfitMap loadOutfits(const std::filesystem::path &path) {
    OutfitMap outfits;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return outfits;
    }
    std::string content;
    try {
        content.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    } catch (const std::ios_base::failure &) {
        warn("Cannot read outfits at " + path.string());
        return outfits;
    }
    boost::system::error_code error;
    const boost::json::value root = boost::json::parse(content, error);
    if (error || !root.is_object()) {
        warn("Cannot parse outfits at " + path.string());
        return outfits;
    }
    const boost::json::value *creatures = root.as_object().if_contains("creatures");
    if (!creatures || !creatures->is_object()) {
        return outfits;
    }
    for (const auto &entry : creatures->as_object()) {
        if (!entry.value().is_object()) {
            continue;
        }
        const boost::json::object &fields = entry.value().as_object();
        OutfitOverride outfit;
        outfit.bodyTag = readString(fields, "body");
        outfit.bodyVariation = readInt(fields, "bodyVariation", 0);
        outfit.textureVariation = readInt(fields, "textureVariation", 1);
        outfit.headHidden = readBool(fields, "headHidden", false);
        outfit.equipmentHidden = readBool(fields, "equipmentHidden", false);
        outfits[std::string(entry.key())] = outfit;
    }
    return outfits;
}

bool saveOutfits(const std::filesystem::path &path, const OutfitMap &outfits) {
    boost::json::object creatures;
    for (const auto &[tag, outfit] : outfits) {
        boost::json::object entry;
        entry["body"] = outfit.bodyTag;
        entry["bodyVariation"] = outfit.bodyVariation;
        entry["textureVariation"] = outfit.textureVariation;
        entry["headHidden"] = outfit.headHidden;
        entry["equipmentHidden"] = outfit.equipmentHidden;
        creatures[tag] = std::move(entry);
    }
    boost::json::object root;
    root["version"] = kOutfitFileVersion;
    root["creatures"] = std::move(creatures);

    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
    }
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        warn("Cannot write outfits to " + path.string());
        return false;
    }
    output << boost::json::serialize(root) << '\n';
    return static_cast<bool>(output);
}

} // namespace game

} // namespace reone
