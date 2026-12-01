/*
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

#include "frametrace.h"

#include <boost/json.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <gtest/gtest.h>

namespace reone {

TEST(FrameTraceTest, FlushesMultipleChunksAsValidJson) {
    const auto path = std::filesystem::temp_directory_path() /
                      ("kotor-modern-frametrace-" + std::to_string(
                          std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    {
        FrameTrace trace(path);
        for (int i = 0; i < FrameTrace::kFlushInterval * 2 + 2; ++i) {
            trace.record();
        }
    }

    std::ifstream input(path, std::ios::binary);
    ASSERT_TRUE(input.is_open());
    const std::string contents(std::istreambuf_iterator<char>(input), {});
    boost::json::value document;
    ASSERT_NO_THROW(document = boost::json::parse(contents));
    const auto &object = document.as_object();
    EXPECT_EQ(FrameTrace::kFlushInterval * 2 + 1,
              object.at("traceEvents").as_array().size());
    EXPECT_EQ(FrameTrace::kFlushInterval * 2 + 1,
              object.at("metadata").as_object().at("frames").as_int64());

    input.close();
    std::error_code error;
    std::filesystem::remove(path, error);
    EXPECT_FALSE(error);
}

} // namespace reone
