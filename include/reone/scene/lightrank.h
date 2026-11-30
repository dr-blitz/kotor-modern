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

namespace reone {

namespace scene {

/** What decides which lights take the limited light slots. */
struct LightRank {
    bool directional {false};
    bool priority {false};
    float distance2 {0.0f}; ///< squared distance to the camera
};

/** Directional lights come first, then priority ones (combat lights), then the closest. */
inline bool lightRanksBefore(const LightRank &a, const LightRank &b) {
    if (a.directional != b.directional) {
        return a.directional;
    }
    if (a.priority != b.priority) {
        return a.priority;
    }
    return a.distance2 < b.distance2;
}

} // namespace scene

} // namespace reone
