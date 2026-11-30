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

#pragma once

#include <chrono>

namespace reone {

namespace graphics {

/**
 * The time point the frame after the one that just ended is due at.
 *
 * Deadlines advance by one interval a frame, so jitter in a single frame does
 * not accumulate; when more than one interval behind, the deadline resyncs to
 * now rather than bursting frames to catch up.
 */
std::chrono::steady_clock::time_point nextDeadline(
    std::chrono::steady_clock::time_point now,
    std::chrono::steady_clock::time_point deadline,
    std::chrono::steady_clock::duration interval);

/** Holds the frame rate to a maximum by waiting at the end of a frame. */
class FrameLimiter {
public:
    ~FrameLimiter();

    /** 0 or less is unlimited; takes effect from the next wait(). */
    void setMaxFps(int fps);

    /** Returns once the frame is due; the first call after a change only arms the deadline. */
    void wait();

private:
    int _fps {0};
    bool _armed {false};
    bool _timerRaised {false};
    std::chrono::steady_clock::time_point _deadline;
};

} // namespace graphics

} // namespace reone
