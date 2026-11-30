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

#include "reone/scene/render/pipeline/pbr.h"

using namespace reone::scene;

TEST(PBRPostProcessing, routeCoversAllFXAAAndSharpenCombinationsWithAndWithoutBloom) {
    for (bool bloom : {false, true}) {
        for (bool fxaa : {false, true}) {
            for (bool sharpen : {false, true}) {
                detail::PBRPostProcessingRoute route(bloom);
                if (fxaa) {
                    EXPECT_NE(route.nextTarget(), route.workingTarget());
                    route.completeEffectPass();
                }
                if (sharpen) {
                    EXPECT_NE(route.nextTarget(), route.workingTarget());
                    route.completeEffectPass();
                }
                EXPECT_EQ(route.workingTarget() != detail::PBRPostProcessingTarget::output,
                          route.needsFinalBlit())
                    << "bloom=" << bloom << ", fxaa=" << fxaa << ", sharpen=" << sharpen;
            }
        }
    }
}

TEST(PBRPostProcessing, halfResolutionRoundsUpAndNeverReachesZero) {
    auto even = detail::halfResolutionSize(glm::ivec2(1280, 720));
    EXPECT_EQ(640, even.x);
    EXPECT_EQ(360, even.y);

    auto odd = detail::halfResolutionSize(glm::ivec2(1279, 719));
    EXPECT_EQ(640, odd.x);
    EXPECT_EQ(360, odd.y);

    auto tiny = detail::halfResolutionSize(glm::ivec2(1, 1));
    EXPECT_EQ(1, tiny.x);
    EXPECT_EQ(1, tiny.y);

    auto zero = detail::halfResolutionSize(glm::ivec2(0, 0));
    EXPECT_EQ(1, zero.x);
    EXPECT_EQ(1, zero.y);
}
