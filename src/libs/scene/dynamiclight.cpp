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

#include "reone/scene/dynamiclight.h"

#include "reone/graphics/animation.h"
#include "reone/graphics/model.h"
#include "reone/graphics/modelnode.h"
#include "reone/scene/graph.h"
#include "reone/scene/node/light.h"
#include "reone/scene/node/model.h"
#include "reone/scene/types.h"

using namespace reone::graphics;

namespace reone {

namespace scene {

static constexpr char kLightNodeName[] = "dynamic_light";

DynamicLight::DynamicLight(ISceneGraph &graph) :
    _graph(graph) {
    auto root = std::make_shared<ModelNode>(0, "dynamic_light_root", glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), true, nullptr);
    auto node = std::make_shared<ModelNode>(1, kLightNodeName, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), true, root.get());
    node->setLight(std::make_shared<ModelNode::Light>());
    root->addChild(node);
    auto model = std::make_shared<Model>("dynamic_light", 0, root, std::vector<std::shared_ptr<Animation>>(), "", 1.0f);
    model->init();
    _model = graph.newModel(std::move(model), ModelUsage::Equipment);
    _light = static_cast<LightSceneNode *>(_model->getNodeByName(kLightNodeName));
    // Combat lights must not lose their slot to a distant room's.
    _light->setPriority(true);
    _model->setEnabled(false);
}

void DynamicLight::attachTo(ModelSceneNode &host, const std::string &nodeName) {
    detach();
    host.attach(nodeName, *_model);
}

void DynamicLight::detach() {
    if (auto parent = _model->parent()) {
        // A model keeps what it carries in its attachments; one that is not a model holds only children.
        if (parent->type() == SceneNodeType::Model) {
            static_cast<ModelSceneNode *>(parent)->detach(*_model);
        } else {
            parent->removeChild(*_model);
        }
    }
}

void DynamicLight::show(const glm::vec3 &color, float radius, float multiplier) {
    _light->setColor(color);
    _light->setRadius(std::min(radius, kMaxRadius));
    _light->setMultiplier(multiplier);
    setShown(true);
}

void DynamicLight::hide() {
    setShown(false);
}

void DynamicLight::setShown(bool shown) {
    _model->setEnabled(shown);
}

bool DynamicLight::isShown() const {
    return _model->isEnabled();
}

} // namespace scene

} // namespace reone
