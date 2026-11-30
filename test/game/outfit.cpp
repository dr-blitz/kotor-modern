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

#include <fstream>

#include <gtest/gtest.h>

#include "reone/game/outfit.h"
#include "reone/system/logger.h"

using namespace reone::game;

namespace {

OutfitOverride bodyLook(const std::string &tag, int bodyVariation, int textureVariation) {
    OutfitOverride outfit;
    outfit.bodyTag = tag;
    outfit.bodyVariation = bodyVariation;
    outfit.textureVariation = textureVariation;
    return outfit;
}

} // namespace

TEST(Outfit, outfitBodyLook_without_an_outfit_keeps_the_equipment) {
    EXPECT_FALSE(outfitBodyLook(std::nullopt, false, 3).has_value());
}

TEST(Outfit, outfitBodyLook_takes_the_named_item_look) {
    const auto look = outfitBodyLook(bodyLook("g_a_class4001", 2, 5), false, 1);
    ASSERT_TRUE(look.has_value());
    EXPECT_EQ(2, look->first);
    EXPECT_EQ(5, look->second);
}

TEST(Outfit, outfitBodyLook_hiding_the_armour_shows_the_plain_body) {
    OutfitOverride outfit;
    outfit.equipmentHidden = true;
    const auto look = outfitBodyLook(outfit, false, 4);
    ASSERT_TRUE(look.has_value());
    EXPECT_EQ(0, look->first);
    EXPECT_EQ(4, look->second);
}

TEST(Outfit, outfitBodyLook_a_named_body_outranks_a_hidden_armour) {
    OutfitOverride outfit = bodyLook("g_a_class4001", 2, 5);
    outfit.equipmentHidden = true;
    const auto look = outfitBodyLook(outfit, false, 1);
    ASSERT_TRUE(look.has_value());
    EXPECT_EQ(2, look->first);
    EXPECT_EQ(5, look->second);
}

TEST(Outfit, outfitBodyLook_an_outfit_with_neither_change_gives_none) {
    EXPECT_FALSE(outfitBodyLook(OutfitOverride {}, false, 1).has_value());
}

// A disguise holds the appearance as it is, and so the body look too.
TEST(Outfit, outfitBodyLook_a_disguise_outranks_the_outfit) {
    EXPECT_FALSE(outfitBodyLook(bodyLook("g_a_class4001", 2, 5), true, 1).has_value());
    OutfitOverride hidden;
    hidden.equipmentHidden = true;
    EXPECT_FALSE(outfitBodyLook(hidden, true, 1).has_value());
}

TEST(Outfit, save_and_load_round_trip) {
    const auto dir = std::filesystem::temp_directory_path() / "kotor-e2-outfit";
    std::filesystem::remove_all(dir);
    const auto path = dir / "nested" / "outfits.json";

    OutfitOverride armour = bodyLook("g_a_class8001", 3, 2);
    armour.headHidden = true;
    OutfitOverride plain;
    plain.equipmentHidden = true;
    plain.textureVariation = 4;

    OutfitMap saved;
    saved.emplace("player", armour);
    saved.emplace("bastila", plain);
    ASSERT_TRUE(saveOutfits(path, saved));

    const OutfitMap loaded = loadOutfits(path);
    EXPECT_EQ(saved, loaded);
    std::filesystem::remove_all(dir);
}

TEST(Outfit, missing_file_loads_as_none) {
    EXPECT_TRUE(loadOutfits("C:/no/such/kotor-e2-outfits.json").empty());
}

TEST(Outfit, broken_json_loads_as_none) {
    const auto dir = std::filesystem::temp_directory_path() / "kotor-e2-outfit-bad";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto path = dir / "outfits.json";
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output << "{";
    }
    EXPECT_TRUE(loadOutfits(path).empty());
    std::filesystem::remove_all(dir);
}

// outfit.cpp logs through Logger::append. The real logger lives in the system
// library; this target only needs the calls to link.
namespace reone {

Logger Logger::instance;
Logger::Logger() = default;
void Logger::deinit() {}
void Logger::append(std::string, LogChannel, LogSeverity) {}

} // namespace reone

TEST(Outfit, outfit_equality_covers_every_field) {
    const OutfitOverride base = bodyLook("g_a_class4001", 2, 5);
    EXPECT_EQ(base, bodyLook("g_a_class4001", 2, 5));
    EXPECT_NE(base, bodyLook("g_a_class4002", 2, 5));
    EXPECT_NE(base, bodyLook("g_a_class4001", 3, 5));
    EXPECT_NE(base, bodyLook("g_a_class4001", 2, 6));
    OutfitOverride headHidden = base;
    headHidden.headHidden = true;
    EXPECT_NE(base, headHidden);
    OutfitOverride equipmentHidden = base;
    equipmentHidden.equipmentHidden = true;
    EXPECT_NE(base, equipmentHidden);
}
