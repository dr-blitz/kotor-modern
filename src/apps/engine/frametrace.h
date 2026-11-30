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
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

namespace reone {

/**
 * Records one Chrome-trace event per presented frame: its start and its
 * duration up to the next frame. Open the file in chrome://tracing or Perfetto.
 */
class FrameTrace {
public:
    static constexpr int kMaxFrames = 200000;
    static constexpr int kFlushInterval = 600;

    explicit FrameTrace(std::filesystem::path path) :
        _path(std::move(path)) {}

    ~FrameTrace();

    /** Call right after a frame is presented. */
    void record();

private:
    void flush();

    std::filesystem::path _path;
    std::optional<std::chrono::steady_clock::time_point> _first;
    std::optional<std::chrono::steady_clock::time_point> _previous;
    std::ofstream _out;
    std::string _events;
    std::size_t _flushed {0}; // bytes of _events already in the file, before the footer
    int _frames {0}; // frames with a duration, which is those before the last presented one
    int _sinceFlush {0};
};

} // namespace reone
