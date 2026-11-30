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

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>

namespace reone {

namespace game {

/**
 * A look a creature wears over its equipment, as an Outfitter does in the
 * sequel MMO: the armour's statistics stay the equipped item's, and only the
 * body model, its texture and the head shown change.
 *
 * The look is kept as the variation numbers it was chosen by, so it survives
 * an item that is sold, and the tag names the item the player picked.
 */
struct OutfitOverride {
    /** The tag of the body item whose look is worn; empty for none. */
    std::string bodyTag;
    /** The appearance.2da body column the look takes, counted from 0. */
    int bodyVariation {0};
    /** The texture number the look takes, as items number their textures. */
    int textureVariation {1};
    /** The head is not drawn, and neither is a helmet over it. */
    bool headHidden {false};
    /** The equipped body's look gives way to the plain body. */
    bool equipmentHidden {false};
};

inline bool operator==(const OutfitOverride &left, const OutfitOverride &right) {
    return left.bodyTag == right.bodyTag &&
           left.bodyVariation == right.bodyVariation &&
           left.textureVariation == right.textureVariation &&
           left.headHidden == right.headHidden &&
           left.equipmentHidden == right.equipmentHidden;
}

inline bool operator!=(const OutfitOverride &left, const OutfitOverride &right) {
    return !(left == right);
}

/**
 * The body variation and texture variation an outfit gives the body, if it
 * gives one: the item it names first, then a plain body for a hidden armour.
 * A disguise keeps its own look and outranks the outfit; \p shownTexture is
 * the texture variation the creature shows, which a plain body keeps.
 */
inline std::optional<std::pair<int, int>> outfitBodyLook(
    const std::optional<OutfitOverride> &outfit,
    bool disguised,
    int shownTextureVariation) {
    if (!outfit || disguised) {
        return std::nullopt;
    }
    if (!outfit->bodyTag.empty()) {
        return std::make_pair(outfit->bodyVariation, outfit->textureVariation);
    }
    if (outfit->equipmentHidden) {
        return std::make_pair(0, shownTextureVariation);
    }
    return std::nullopt;
}

/** The outfits of a game, by the tag of the creature that wears each. */
using OutfitMap = std::map<std::string, OutfitOverride>;

/**
 * Reads the outfits kept at path. A file that is missing reads as none; one
 * that cannot be read or parsed reads as none of what it holds, rather than
 * failing the load: an outfit is cosmetic.
 */
OutfitMap loadOutfits(const std::filesystem::path &path);

/** Writes the outfits at path, creating the directory above it; false when it cannot be written. */
bool saveOutfits(const std::filesystem::path &path, const OutfitMap &outfits);

} // namespace game

} // namespace reone
