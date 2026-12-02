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

#include "reone/graphics/animation.h"
#include "reone/graphics/model.h"
#include "reone/graphics/modelnode.h"
#include "reone/graphics/options.h"
#include "reone/scene/dynamiclight.h"
#include "reone/scene/graph.h"
#include "reone/scene/node/light.h"
#include "reone/scene/node/model.h"
#include "reone/system/threadutil.h"

#include "../fixtures/audio.h"
#include "../fixtures/graphics.h"
#include "../fixtures/resource.h"
#include "../fixtures/scene.h"

using namespace reone;
using namespace reone::audio;
using namespace reone::graphics;
using namespace reone::resource;
using namespace reone::scene;

namespace {

struct DynamicLightFixture {
    GraphicsOptions graphicsOpt;
    MockRenderPipelineFactory pipelineFactory;
    TestGraphicsModule graphicsModule;
    TestAudioModule audioModule;
    TestResourceModule resourceModule;
    std::unique_ptr<SceneGraph> scene;

    DynamicLightFixture() {
        markMainThread();
        graphicsModule.init();
        audioModule.init();
        resourceModule.init();
        scene = std::make_unique<SceneGraph>("test", pipelineFactory, graphicsOpt, graphicsModule.services(),
                                             audioModule.services(), resourceModule.services());
    }

    std::shared_ptr<ModelSceneNode> newHost() {
        auto root = std::make_shared<ModelNode>(0, "host_root", glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), true, nullptr);
        auto model = std::make_shared<Model>("host", 0, root, std::vector<std::shared_ptr<Animation>>(), "", 1.0f);
        model->init();
        return scene->newModel(model, ModelUsage::Creature);
    }
};

} // namespace

TEST(DynamicLight, startsOffAndShowSetsTheLight) {
    DynamicLightFixture f;
    DynamicLight light(*f.scene);
    EXPECT_FALSE(light.isShown());
    light.show(glm::vec3(1.0f, 0.0f, 0.0f), 500.0f, 2.0f);
    EXPECT_TRUE(light.isShown());
    EXPECT_LT(light.light().radius(), 100.0f); // never directional
    EXPECT_FALSE(light.light().isDirectional());
    EXPECT_FLOAT_EQ(2.0f, light.light().multiplier());
    EXPECT_TRUE(light.light().isPriority());
    light.hide();
    EXPECT_FALSE(light.isShown());
}

TEST(DynamicLight, reattachingMovesTheLightWithoutMakingNodes) {
    DynamicLightFixture f;
    auto first = f.newHost();
    auto second = f.newHost();
    auto firstNode = first->getNodeByName("host_root");
    auto secondNode = second->getNodeByName("host_root");
    DynamicLight light(*f.scene);
    light.attachTo(*first, "host_root");
    EXPECT_EQ(firstNode, light.model().parent());
    light.attachTo(*second, "host_root");
    EXPECT_EQ(secondNode, light.model().parent());
    EXPECT_EQ(0u, firstNode->children().count(&light.model()));
    light.detach();
    EXPECT_EQ(nullptr, light.model().parent());
}
