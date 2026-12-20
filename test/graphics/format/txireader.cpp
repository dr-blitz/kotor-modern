/*
 * Copyright (c) 2020-2023 The reone project contributors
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

#include <gtest/gtest.h>

#include "reone/graphics/format/txireader.h"
#include "reone/system/stream/memoryinput.h"
#include "reone/system/stringbuilder.h"

using namespace reone;
using namespace reone::graphics;

TEST(TxiReader, should_load_txi) {
    // given
    auto txiBytes = StringBuilder()
                        .append("blending additive\n")
                        .append("spacingr 0.015625")
                        .string();
    auto txi = MemoryInputStream(txiBytes);
    auto reader = TxiReader();

    // when
    reader.load(txi);

    // then
    auto features = reader.features();
    EXPECT_EQ(static_cast<int>(Texture::Blending::Additive), static_cast<int>(features.blending));
    EXPECT_FLOAT_EQ(features.spacingR, 0.015625f);
}

TEST(TxiReader, should_handle_empty_and_whitespace_txi) {
    for (const char *input : {"", "   \n\t\r\n   "}) {
        auto txi = MemoryInputStream(std::string(input));
        auto reader = TxiReader();

        EXPECT_NO_THROW(reader.load(txi));
        const auto &features = reader.features();
        EXPECT_FALSE(features.decal);
        EXPECT_EQ(static_cast<int>(Texture::Blending::None), static_cast<int>(features.blending));
        EXPECT_TRUE(features.upperLeftCoords.empty());
        EXPECT_TRUE(features.lowerRightCoords.empty());
    }
}

TEST(TxiReader, should_ignore_bare_keys_missing_values_like_hd_packs) {
    // Pattern observed in Workshop HD texture packs (LEH_panel01.txi / NAR_tr03.txi)
    auto txiBytes = StringBuilder()
                        .append("envmaptexture \n")
                        .append("\n")
                        .append("decal 1\n")
                        .append("bumpyshinytexture \n")
                        .append("\n")
                        .append("blending \n")
                        .append("unknownbarekey\n")
                        .string();
    auto txi = MemoryInputStream(txiBytes);
    auto reader = TxiReader();

    EXPECT_NO_THROW(reader.load(txi));
    const auto &features = reader.features();
    EXPECT_TRUE(features.decal);
    EXPECT_TRUE(features.envmapTexture.empty());
    EXPECT_TRUE(features.bumpyShinyTexture.empty());
    EXPECT_EQ(static_cast<int>(Texture::Blending::None), static_cast<int>(features.blending));
}

TEST(TxiReader, should_handle_malformed_coords_and_invalid_numbers) {
    // Non-positive coord counts must keep State::None
    {
        auto txiBytes = StringBuilder()
                            .append("upperleftcoords 0\n")
                            .append("lowerrightcoords -2\n")
                            .append("decal 1\n")
                            .string();
        auto txi = MemoryInputStream(txiBytes);
        auto reader = TxiReader();

        EXPECT_NO_THROW(reader.load(txi));
        EXPECT_TRUE(reader.features().decal);
        EXPECT_TRUE(reader.features().upperLeftCoords.empty());
        EXPECT_TRUE(reader.features().lowerRightCoords.empty());
    }

    // A short coord line is padded with zeros and a non-numeric one reads as zeros; neither stops the list
    {
        auto txiBytes = StringBuilder()
                            .append("upperleftcoords 2\n")
                            .append("0.1 0.2\n")
                            .append("\n")
                            .append("foo bar baz\n")
                            .append("decal 1\n")
                            .string();
        auto txi = MemoryInputStream(txiBytes);
        auto reader = TxiReader();

        EXPECT_NO_THROW(reader.load(txi));
        const auto &features = reader.features();
        EXPECT_TRUE(features.decal);
        ASSERT_EQ(features.upperLeftCoords.size(), 2u);
        EXPECT_FLOAT_EQ(features.upperLeftCoords[0].x, 0.1f);
        EXPECT_FLOAT_EQ(features.upperLeftCoords[0].y, 0.2f);
        EXPECT_FLOAT_EQ(features.upperLeftCoords[0].z, 0.0f);
        EXPECT_EQ(features.upperLeftCoords[1], glm::vec3(0.0f));
        EXPECT_TRUE(features.lowerRightCoords.empty());
    }

    // Invalid numeric scalar values must not throw and must not block subsequent lines
    {
        auto txiBytes = StringBuilder()
                            .append("wateralpha not_a_float\n")
                            .append("cube invalid\n")
                            .append("decal 1\n")
                            .string();
        auto txi = MemoryInputStream(txiBytes);
        auto reader = TxiReader();

        EXPECT_NO_THROW(reader.load(txi));
        const auto &features = reader.features();
        EXPECT_FLOAT_EQ(features.waterAlpha, -1.0f);
        EXPECT_FALSE(features.cube);
        EXPECT_TRUE(features.decal);
    }

    // A list without a count runs to endlist
    {
        auto txiBytes = StringBuilder()
                            .append("upperleftcoords bad\n")
                            .append("0.5 0.5 0\n")
                            .append("endlist\n")
                            .append("decal 1\n")
                            .string();
        auto txi = MemoryInputStream(txiBytes);
        auto reader = TxiReader();

        EXPECT_NO_THROW(reader.load(txi));
        ASSERT_EQ(reader.features().upperLeftCoords.size(), 1u);
        EXPECT_TRUE(reader.features().decal);
    }

    // Valid coords still parse as expected
    {
        auto txiBytes = StringBuilder()
                            .append("upperleftcoords 1\n")
                            .append("0.25 0.5 0.0\n")
                            .append("lowerrightcoords 1\n")
                            .append("0.75 1.0 0.0\n")
                            .append("decal 1\n")
                            .string();
        auto txi = MemoryInputStream(txiBytes);
        auto reader = TxiReader();

        EXPECT_NO_THROW(reader.load(txi));
        const auto &features = reader.features();
        ASSERT_EQ(features.upperLeftCoords.size(), 1u);
        ASSERT_EQ(features.lowerRightCoords.size(), 1u);
        EXPECT_FLOAT_EQ(features.upperLeftCoords[0].x, 0.25f);
        EXPECT_FLOAT_EQ(features.upperLeftCoords[0].y, 0.5f);
        EXPECT_FLOAT_EQ(features.lowerRightCoords[0].x, 0.75f);
        EXPECT_FLOAT_EQ(features.lowerRightCoords[0].y, 1.0f);
        EXPECT_TRUE(features.decal);
    }

    // Overflow and excessive coord counts must not reserve/allocate up front; the lines after are coordinates
    {
        auto txiBytes = StringBuilder()
                            .append("upperleftcoords 999999999999\n")
                            .append("upperleftcoords 100000000\n")
                            .append("lowerrightcoords 100000000\n")
                            .append("decal 1\n")
                            .string();
        auto txi = MemoryInputStream(txiBytes);
        auto reader = TxiReader();

        EXPECT_NO_THROW(reader.load(txi));
        const auto &features = reader.features();
        EXPECT_EQ(features.upperLeftCoords.size(), 3u);
        EXPECT_LT(features.upperLeftCoords.capacity(), 1024u);
        EXPECT_TRUE(features.lowerRightCoords.empty());
        EXPECT_FALSE(features.decal);
    }
}
