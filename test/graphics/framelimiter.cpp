/*
 * Copyright (c) 2025 The reone project contributors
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

#include <gtest/gtest.h>

#include "reone/graphics/framelimiter.h"

using namespace std::chrono;

using namespace reone::graphics;

TEST(FrameLimiter, nextDeadline_on_time_frame_advances_one_interval) {
    auto t0 = steady_clock::time_point(seconds(10));
    auto interval = milliseconds(16);
    EXPECT_EQ(t0 + interval, nextDeadline(t0 + milliseconds(5), t0, interval));
}

TEST(FrameLimiter, nextDeadline_late_by_less_than_an_interval_keeps_cadence) {
    auto t0 = steady_clock::time_point(seconds(10));
    auto interval = milliseconds(16);
    // 20 ms after the old deadline: 4 ms past the new one, so it stays on the grid.
    EXPECT_EQ(t0 + interval, nextDeadline(t0 + milliseconds(20), t0, interval));
}

TEST(FrameLimiter, nextDeadline_late_by_more_than_an_interval_resyncs_to_now) {
    auto t0 = steady_clock::time_point(seconds(10));
    auto interval = milliseconds(16);
    auto now = t0 + milliseconds(100);
    EXPECT_EQ(now, nextDeadline(now, t0, interval));
}

TEST(FrameLimiter, nextDeadline_exactly_one_interval_behind_keeps_cadence) {
    auto t0 = steady_clock::time_point(seconds(10));
    auto interval = milliseconds(16);
    EXPECT_EQ(t0 + interval, nextDeadline(t0 + interval * 2, t0, interval));
}

TEST(FrameLimiter, first_wait_only_arms_and_unlimited_never_waits) {
    FrameLimiter limiter;
    auto start = steady_clock::now();
    limiter.setMaxFps(20);
    limiter.wait(); // arms
    EXPECT_LT(steady_clock::now() - start, milliseconds(40));
    limiter.wait(); // one 50 ms interval
    EXPECT_GE(steady_clock::now() - start, milliseconds(49));
    limiter.setMaxFps(0);
    start = steady_clock::now();
    for (int i = 0; i < 10; ++i) {
        limiter.wait();
    }
    EXPECT_LT(steady_clock::now() - start, milliseconds(40));
}
