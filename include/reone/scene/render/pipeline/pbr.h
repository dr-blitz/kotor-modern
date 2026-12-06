/*
 * Copyright (c) 2020-2023 The reone project contributors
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

#include "reone/graphics/options.h"
#include "../pipeline.h"

namespace reone {

namespace graphics {

class Dlaa;
class RtShadows;

}

namespace scene {

namespace detail {

enum class PBRPostProcessingTarget {
    output,
    ping,
    pong
};

class PBRPostProcessingRoute {
public:
    explicit PBRPostProcessingRoute(bool bloom) :
        _workingTarget(bloom ? PBRPostProcessingTarget::ping : PBRPostProcessingTarget::output) {
    }

    PBRPostProcessingTarget workingTarget() const { return _workingTarget; }

    PBRPostProcessingTarget nextTarget() const {
        return _workingTarget == PBRPostProcessingTarget::ping
                   ? PBRPostProcessingTarget::pong
                   : PBRPostProcessingTarget::ping;
    }

    void completeEffectPass() { _workingTarget = nextTarget(); }

    bool needsFinalBlit() const { return _workingTarget != PBRPostProcessingTarget::output; }

private:
    PBRPostProcessingTarget _workingTarget;
};

inline glm::ivec2 halfResolutionSize(const glm::ivec2 &size) {
    return glm::ivec2(std::max(1, (size.x + 1) / 2), std::max(1, (size.y + 1) / 2));
}

} // namespace detail

class PBRRenderPipeline : public RenderPipelineBase {
public:
    PBRRenderPipeline(glm::ivec2 targetSize,
                      graphics::GraphicsOptions &options,
                      graphics::Context &context,
                      graphics::MeshRegistry &meshRegistry,
                      graphics::PBRTextures &pbrTextures,
                      graphics::ShaderRegistry &shaderRegistry,
                      graphics::IStatistic &statistic,
                      graphics::TextureRegistry &textureRegistry,
                      graphics::Uniforms &uniforms,
                      const graphics::MaterialOverrides *materialOverrides = nullptr) :
        RenderPipelineBase(
            std::move(targetSize),
            options,
            context,
            meshRegistry,
            shaderRegistry,
            statistic,
            textureRegistry,
            uniforms),
        _pbrTextures(pbrTextures),
        _materialOverrides(materialOverrides) {
    }

    void init() override;
    void invalidateHistory() override;

    graphics::Texture &render(const FrameEffects &effects) override;

    graphics::Texture *velocity() override { return _targets.cbVelocity.get(); }
    graphics::Texture *sceneDepth() override { return _targets.dbGBuffer.get(); }

private:
    struct RenderTargets {
        std::shared_ptr<graphics::Texture> cbGBufDiffuse;
        std::shared_ptr<graphics::Texture> cbGBufLightmap;
        std::shared_ptr<graphics::Texture> cbGBufSelfIllum;
        std::shared_ptr<graphics::Texture> cbGBufEyeNormal;
        std::shared_ptr<graphics::Texture> cbDeferredOpaque1;
        std::shared_ptr<graphics::Texture> cbDeferredOpaque2;
        std::shared_ptr<graphics::Texture> cbTransparentGeometry1;
        std::shared_ptr<graphics::Texture> cbTransparentGeometry2;
        std::shared_ptr<graphics::Texture> cbSSAO;
        std::shared_ptr<graphics::Texture> cbSSR;
        std::shared_ptr<graphics::Texture> cbVelocity;
        std::shared_ptr<graphics::Texture> cbGI;
        std::shared_ptr<graphics::Texture> cbGIBlur;
        std::shared_ptr<graphics::Texture> cbGIHistory;
        std::shared_ptr<graphics::Texture> cbLuminance;
        std::shared_ptr<graphics::Texture> cbAutoExposure;
        std::shared_ptr<graphics::Texture> cbAutoExposureHistory;
        std::shared_ptr<graphics::Texture> cbTaaHistory;
        std::shared_ptr<graphics::Texture> cbRtLitHistory;
        std::shared_ptr<graphics::Texture> cbPing;
        std::shared_ptr<graphics::Texture> cbPingHalf;
        std::shared_ptr<graphics::Texture> cbPong;
        std::shared_ptr<graphics::Texture> cbPongHalf;
        std::shared_ptr<graphics::Texture> cbOutput;

        std::shared_ptr<graphics::Renderbuffer> dbCommon;
        std::shared_ptr<graphics::Renderbuffer> dbCommonHalf;
        std::shared_ptr<graphics::Texture> dbGBuffer;
        std::shared_ptr<graphics::Texture> dbDirectionalLightShadows;
        std::shared_ptr<graphics::Texture> dbPointLightShadows;
        std::shared_ptr<graphics::Texture> dbOutput;

        std::shared_ptr<graphics::Framebuffer> fbPointLightShadows;
        std::shared_ptr<graphics::Framebuffer> fbDirLightShadows;
        std::shared_ptr<graphics::Framebuffer> fbOpaqueGeometry;
        std::shared_ptr<graphics::Framebuffer> fbDeferredCombine;
        std::shared_ptr<graphics::Framebuffer> fbTransparentGeometry;
        std::shared_ptr<graphics::Framebuffer> fbSSAO;
        std::shared_ptr<graphics::Framebuffer> fbSSR;
        std::shared_ptr<graphics::Framebuffer> fbVelocity;
        std::shared_ptr<graphics::Framebuffer> fbGI;
        std::shared_ptr<graphics::Framebuffer> fbGIBlur;
        std::shared_ptr<graphics::Framebuffer> fbGIHistory;
        std::shared_ptr<graphics::Framebuffer> fbLuminance;
        std::shared_ptr<graphics::Framebuffer> fbAutoExposure;
        std::shared_ptr<graphics::Framebuffer> fbAutoExposureHistory;
        std::shared_ptr<graphics::Framebuffer> fbTaaHistory;
        std::shared_ptr<graphics::Framebuffer> fbRtLitHistory;
        std::shared_ptr<graphics::Framebuffer> fbPing;
        std::shared_ptr<graphics::Framebuffer> fbPingHalf;
        std::shared_ptr<graphics::Framebuffer> fbPong;
        std::shared_ptr<graphics::Framebuffer> fbPongHalf;
        std::shared_ptr<graphics::Framebuffer> fbOutput;
    };

    graphics::PBRTextures &_pbrTextures;
    const graphics::MaterialOverrides *_materialOverrides {nullptr};

    RenderTargets _targets;

    glm::mat4 _prevViewProjection {1.0f};
    bool _hasPrevViewProjection {false};

    /** The history copy holds the previous frame's lit opaque colour. */
    bool _giHistoryValid {false};
    /** Seeded after the first auto-exposure pass so frame 0 snaps without lag. */
    bool _exposureHistoryValid {false};
    /** Previous resolved HDR frame and camera pose for TAA reprojection and cut detection. */
    bool _taaHistoryValid {false};
    bool _hasPrevCamera {false};
    bool _hasCurrCamera {false};
    glm::vec3 _prevCameraPos {0.0f};
    glm::vec3 _prevCameraForward {0.0f, 0.0f, -1.0f};
    glm::vec3 _currCameraPos {0.0f};
    glm::vec3 _currCameraForward {0.0f, 0.0f, -1.0f};

    /** The combine reads the RT shadow/reflection textures this frame; channel k shadows shader light _rtShadowLightIndices[k]. */
    bool _rtShadowsActive {false};
    bool _rtReflectionsActive {false};
    glm::vec4 _rtShadowLightIndices {-1.0f};
    uint32_t _rtFrameIndex {0};
    bool _rtLitHistoryValid {false};
    glm::mat4 _rtPrevView {1.0f};
    glm::mat4 _rtPrevViewProj {1.0f};
    glm::vec3 _rtPrevCameraPos {0.0f};
    glm::vec3 _rtPrevCameraForward {0.0f, 0.0f, -1.0f};
    bool _rtHasPrevCamera {false};

    void initRenderTargets();
    void initSSAOSamples();

    void renderSSAO(float sampleRadius, float bias);
    void renderSSR(float bias, float pixelStride, float maxSteps);
    void renderVelocity();
    void renderSSGI();
    bool giActive() const;
    void applyDLAA(graphics::Dlaa &dlaa);
    graphics::RtEvaluateResult applyRtEffects(graphics::RtShadows &rtShadows, const RtShadowInputs &inputs);
    void captureRtLitHistory(const RtShadowInputs &inputs);
    void applyTAA();
    void drawVelocity(graphics::Framebuffer &dst, float debugGain);
    void applyBloom(graphics::Texture &scene, graphics::Framebuffer &destination, float threshold, float intensity);
    void applyAdaptiveSharpen(graphics::Texture &scene, graphics::Framebuffer &destination);

    // Render Passes

    void combineOpaqueGeometry(const glm::vec3 &clearColor);
    void blendTransparentGeometry();
    void computeAutoExposure(float deltaTime);
    void toneMap();

    void beginDirLightShadowsPass();
    void beginPointLightShadowsPass();
    void beginOpaqueGeometryPass();
    void beginTransparentGeometryPass();
    void beginPostProcessingPass();
    void beginDebugPass();

    void endDirLightShadowsPass();
    void endPointLightShadowsPass();
    void endOpaqueGeometryPass();
    void endTransparentGeometryPass();
    void endPostProcessingPass();
    void endDebugPass();

    // END Render Passes
};

} // namespace scene

} // namespace reone
