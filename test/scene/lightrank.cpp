/*
 * Copyright (c) 2026 The reone project contributors
 * Copyright (c) 2026 dr-blitz
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

#include "reone/scene/lightrank.h"

using namespace reone::scene;

TEST(LightRank, directionalThenPriorityThenClosest) {
    std::vector<LightRank> lights {
        {false, false, 4.0f},
        {false, true, 900.0f},
        {true, false, 1e6f},
        {false, false, 1.0f},
        {false, true, 25.0f}};
    std::sort(lights.begin(), lights.end(), lightRanksBefore);
    EXPECT_TRUE(lights[0].directional);
    EXPECT_TRUE(lights[1].priority);
    EXPECT_FLOAT_EQ(25.0f, lights[1].distance2);
    EXPECT_TRUE(lights[2].priority);
    EXPECT_FLOAT_EQ(1.0f, lights[3].distance2);
    EXPECT_FLOAT_EQ(4.0f, lights[4].distance2);
}

TEST(LightRank, combatLightsSurviveACrowdedRoom) {
    // 40 room lights nearer than a saber light: it still takes one of 32 slots.
    std::vector<LightRank> lights;
    for (int i = 0; i < 40; ++i) {
        lights.push_back({false, false, float(i)});
    }
    lights.push_back({false, true, 1e5f});
    std::sort(lights.begin(), lights.end(), lightRanksBefore);
    lights.resize(32);
    EXPECT_TRUE(std::any_of(lights.begin(), lights.end(), [](auto &l) { return l.priority; }));
}

TEST(LightRank, orderingIsStrictWeak) {
    LightRank a {false, true, 2.0f};
    EXPECT_FALSE(lightRanksBefore(a, a));
}
