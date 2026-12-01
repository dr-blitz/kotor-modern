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

#include "reone/graphics/framelimiter.h"

#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <timeapi.h>
#endif

namespace reone {

namespace graphics {

using Clock = std::chrono::steady_clock;

Clock::time_point nextDeadline(Clock::time_point now, Clock::time_point deadline, Clock::duration interval) {
    deadline += interval;
    if (now - deadline > interval) {
        return now;
    }
    return deadline;
}

FrameLimiter::~FrameLimiter() {
#ifdef _WIN32
    if (_timerRaised) {
        timeEndPeriod(1);
    }
#endif
}

void FrameLimiter::setMaxFps(int fps) {
    fps = fps < 0 ? 0 : fps;
    if (fps == _fps) {
        return;
    }
    _fps = fps;
    _armed = false;
#ifdef _WIN32
    // Without 1 ms timer resolution sleep_for rounds up to the 15.6 ms tick.
    if (fps > 0 && !_timerRaised) {
        _timerRaised = timeBeginPeriod(1) == TIMERR_NOERROR;
    } else if (fps == 0 && _timerRaised) {
        timeEndPeriod(1);
        _timerRaised = false;
    }
#endif
}

void FrameLimiter::wait() {
    if (_fps <= 0) {
        return;
    }
    const auto now = Clock::now();
    if (!_armed) {
        _armed = true;
        _deadline = now;
        return;
    }
    const auto interval = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / _fps));
    _deadline = nextDeadline(now, _deadline, interval);
    const auto sleepUntil = _deadline - std::chrono::milliseconds(1);
    if (Clock::now() < sleepUntil) {
        std::this_thread::sleep_until(sleepUntil);
    }
    while (Clock::now() < _deadline) {
        std::this_thread::yield();
    }
}

} // namespace graphics

} // namespace reone
