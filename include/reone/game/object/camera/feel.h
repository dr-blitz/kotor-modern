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

#include <algorithm>
#include <cmath>

namespace reone {

namespace game {

/**
 * The follow camera's feel, mapped from the options onto the constants the
 * camera was authored with. Every default maps to the authored value, so a
 * configuration that sets nothing behaves as before.
 *
 * The options are whole percentages, which keeps them config-file friendly:
 * the zoom step is percent of the authored step, the zoom-out reach percent of
 * the authored maximum, the smoothing a straight percentage of a 20 per second
 * range around the authored rate, and the turn speed percent of the authored
 * rotation.
 */
constexpr float kBaseMinZoom = 0.5f;
constexpr float kBaseMaxZoom = 2.0f;
constexpr float kBaseZoomStep = 0.25f;
constexpr float kBaseZoomRate = 12.0f;

constexpr int kMinZoomStepPercent = 5;
constexpr int kMaxZoomStepPercent = 50;
constexpr int kMinMaxZoomOutPercent = 100;
constexpr int kMaxMaxZoomOutPercent = 300;
constexpr int kMinZoomSmoothing = 0;
constexpr int kMaxZoomSmoothing = 100;
constexpr int kMinTurnSpeedPercent = 50;
constexpr int kMaxTurnSpeedPercent = 200;

inline int clampZoomStepPercent(int percent) {
    return std::clamp(percent, kMinZoomStepPercent, kMaxZoomStepPercent);
}

inline int clampMaxZoomOutPercent(int percent) {
    return std::clamp(percent, kMinMaxZoomOutPercent, kMaxMaxZoomOutPercent);
}

inline int clampZoomSmoothing(int smoothing) {
    return std::clamp(smoothing, kMinZoomSmoothing, kMaxZoomSmoothing);
}

inline int clampTurnSpeedPercent(int percent) {
    return std::clamp(percent, kMinTurnSpeedPercent, kMaxTurnSpeedPercent);
}

/// The distance one wheel notch moves the camera by, as a power-of-two exponent.
inline float zoomStep(int percent) {
    return kBaseZoomStep * static_cast<float>(clampZoomStepPercent(percent)) / 25.0f;
}

/// The farthest the wheel may bring the camera out.
inline float maxZoom(int percent) {
    return kBaseMaxZoom * static_cast<float>(clampMaxZoomOutPercent(percent)) / 100.0f;
}

/// How fast the camera eases to the wheel's distance, per second.
inline float zoomRate(int smoothing) {
    return 2.0f + static_cast<float>(clampZoomSmoothing(smoothing)) / 100.0f * 20.0f;
}

/// The turn keys' share of their authored speed.
inline float turnSpeedScale(int percent) {
    return static_cast<float>(clampTurnSpeedPercent(percent)) / 100.0f;
}

/// The distance after rolling the wheel \p notches forward, from \p current.
inline float zoomTarget(float current, float notches, float step, float maximum) {
    return std::clamp(current * std::exp2(-step * notches), kBaseMinZoom, std::max(maximum, kBaseMinZoom));
}

} // namespace game

} // namespace reone
