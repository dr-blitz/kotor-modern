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

#include "frametrace.h"

#include <cstdio>

namespace reone {

using Clock = std::chrono::steady_clock;

static long long micros(Clock::duration d) {
    return std::chrono::duration_cast<std::chrono::microseconds>(d).count();
}

FrameTrace::~FrameTrace() {
    flush();
}

void FrameTrace::record() {
    const auto now = Clock::now();
    if (!_first) {
        _first = now;
    } else if (_frames < kMaxFrames) {
        if (!_events.empty()) {
            _events += ',';
        }
        _events += "{\"name\":\"frame\",\"cat\":\"present\",\"ph\":\"X\",\"ts\":" + std::to_string(micros(*_previous - *_first)) +
                   ",\"dur\":" + std::to_string(micros(now - *_previous)) +
                   ",\"pid\":1,\"tid\":1,\"args\":{\"frame\":" + std::to_string(_frames) + "}}";
        ++_frames;
        if (++_sinceFlush >= kFlushInterval) {
            flush();
        }
    }
    _previous = now;
}

void FrameTrace::flush() {
    _sinceFlush = 0;
    if (_path.empty()) {
        return;
    }
    if (!_out.is_open()) {
        _out.open(_path, std::ios::binary | std::ios::trunc);
        if (!_out) {
            return;
        }
        _out << "{\"displayTimeUnit\":\"ms\",\"traceEvents\":[";
    }
    if (_events.size() > _flushed) {
        _out << _events.substr(_flushed);
        _flushed = _events.size();
    }
    // A fixed-width footer is overwritten by the next flush, so a crash still
    // leaves a readable trace and the file is not rewritten from the start.
    const auto footerAt = _out.tellp();
    char footer[96];
    std::snprintf(footer, sizeof(footer),
                  "],\"metadata\":{\"source\":\"kotor-engine\",\"frames\":%07d}}", _frames);
    _out << footer;
    _out.flush();
    _out.seekp(footerAt);
}

} // namespace reone
