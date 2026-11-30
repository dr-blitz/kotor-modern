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

#include <gtest/gtest.h>

#include "reone/game/object/camera/feel.h"

using namespace reone::game;

TEST(CameraFeel, defaults_map_to_the_authored_constants) {
    EXPECT_FLOAT_EQ(kBaseZoomStep, zoomStep(25));
    EXPECT_FLOAT_EQ(kBaseMaxZoom, maxZoom(100));
    EXPECT_FLOAT_EQ(kBaseZoomRate, zoomRate(50));
    EXPECT_FLOAT_EQ(1.0f, turnSpeedScale(100));
}

TEST(CameraFeel, values_are_clamped_to_their_ranges) {
    EXPECT_EQ(kMinZoomStepPercent, clampZoomStepPercent(0));
    EXPECT_EQ(kMaxZoomStepPercent, clampZoomStepPercent(99));
    EXPECT_EQ(kMinMaxZoomOutPercent, clampMaxZoomOutPercent(50));
    EXPECT_EQ(kMaxMaxZoomOutPercent, clampMaxZoomOutPercent(1000));
    EXPECT_EQ(kMinZoomSmoothing, clampZoomSmoothing(-4));
    EXPECT_EQ(kMaxZoomSmoothing, clampZoomSmoothing(400));
    EXPECT_EQ(kMinTurnSpeedPercent, clampTurnSpeedPercent(1));
    EXPECT_EQ(kMaxTurnSpeedPercent, clampTurnSpeedPercent(900));
}

TEST(CameraFeel, mappings_scale_from_the_authored_values) {
    EXPECT_FLOAT_EQ(0.5f, zoomStep(50));
    EXPECT_FLOAT_EQ(4.0f, maxZoom(200));
    EXPECT_FLOAT_EQ(22.0f, zoomRate(100));
    EXPECT_FLOAT_EQ(2.0f, turnSpeedScale(200));
    EXPECT_FLOAT_EQ(6.0f, maxZoom(300));
}

TEST(CameraFeel, a_wheel_notch_scales_the_distance_and_clamps) {
    // Forward notches bring the camera in, back notches out, within the bounds.
    EXPECT_NEAR(0.8409f, zoomTarget(1.0f, 1.0f, 0.25f, 2.0f), 1e-4f);
    EXPECT_NEAR(1.1892f, zoomTarget(1.0f, -1.0f, 0.25f, 2.0f), 1e-4f);
    EXPECT_FLOAT_EQ(kBaseMinZoom, zoomTarget(1.0f, 20.0f, 0.25f, 2.0f));
    EXPECT_FLOAT_EQ(3.0f, zoomTarget(1.0f, -20.0f, 0.25f, 3.0f));
    // A distance beyond a lowered maximum comes back to it.
    EXPECT_FLOAT_EQ(2.0f, zoomTarget(5.0f, -1.0f, 0.25f, 2.0f));
}
