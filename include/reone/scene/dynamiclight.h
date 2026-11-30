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

class ISceneGraph;
class LightSceneNode;
class ModelSceneNode;

/**
 * A point light made at run time, with no resource behind it: a one-node model
 * carrying a light. Make it once per owner and move it about; a scene graph
 * never gives its nodes back, so a light made again each time is a leak.
 * It starts off.
 */
class DynamicLight {
public:
    // Lights this big shine as directional ones.
    static constexpr float kMaxRadius = 99.0f;

    explicit DynamicLight(ISceneGraph &graph);

    /** Hangs the light on \p nodeName of \p host, taking it off wherever it hung. */
    void attachTo(ModelSceneNode &host, const std::string &nodeName);
    /** Takes the light off whatever it hangs on. */
    void detach();

    /** Turns the light on, lighting up to \p radius metres. */
    void show(const glm::vec3 &color, float radius, float multiplier);
    void hide();
    /** Turns the light on or off with the color, radius and multiplier it has. */
    void setShown(bool shown);

    bool isShown() const;
    ISceneGraph &graph() { return _graph; }
    ModelSceneNode &model() { return *_model; }
    std::shared_ptr<ModelSceneNode> modelPtr() { return _model; }
    LightSceneNode &light() { return *_light; }

private:
    ISceneGraph &_graph;
    std::shared_ptr<ModelSceneNode> _model;
    LightSceneNode *_light;
};

} // namespace scene

} // namespace reone
