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

#include "reone/scene/render/pipeline/pbr.h"

#include "reone/graphics/context.h"
#include "reone/graphics/dlaa.h"
#include "reone/graphics/meshregistry.h"
#include "reone/graphics/pbrtextures.h"
#include "reone/graphics/rtshadows.h"
#include "reone/graphics/shaderregistry.h"
#include "reone/graphics/taa.h"
#include "reone/graphics/textureregistry.h"
#include "reone/graphics/textureutil.h"
#include "reone/graphics/uniforms.h"
#include "reone/scene/render/pass/pbr.h"
#include "reone/system/checkutil.h"
#include "reone/system/randomutil.h"
#include "reone/system/threadutil.h"

using namespace reone::graphics;

namespace reone {

namespace scene {

static constexpr float kSSAOSampleRadius = 0.5f;
static constexpr float kSSAOBias = 0.1f;

static constexpr float kSSRBias = 0.25f;
static constexpr float kSSRPixelStride = 4.0f;
static constexpr float kSSRMaxSteps = 64.0f;

static constexpr float kVelocityDebugGain = 50.0f;
static constexpr int kLuminanceSize = 64;

void PBRRenderPipeline::init() {
    checkThat(!_inited, "Pipeline already initialized");
    checkMainThread();

    initRenderTargets();
    if (_options.ssao) {
        initSSAOSamples();
    }

    _inited = true;
}

void PBRRenderPipeline::invalidateHistory() {
    _hasPrevViewProjection = false;
    _giHistoryValid = false;
    _exposureHistoryValid = false;
    _taaHistoryValid = false;
    _hasPrevCamera = false;
    _hasCurrCamera = false;
    _rtLitHistoryValid = false;
    _rtHasPrevCamera = false;
}

void PBRRenderPipeline::initRenderTargets() {
    // Modern lighting keeps the scene as linear HDR until the tone-mapping pass.
    auto sceneFormat = _options.lighting == 1 ? PixelFormat::RGBA16F : PixelFormat::RGBA8;
    auto halfSize = detail::halfResolutionSize(_targetSize);

    // Reusable targets

    _targets.dbCommon = std::make_unique<Renderbuffer>();
    _targets.dbCommon->configure(_targetSize.x, _targetSize.y, PixelFormat::Depth32F);
    _targets.dbCommon->init();

    _targets.dbCommonHalf = std::make_unique<Renderbuffer>();
    _targets.dbCommonHalf->configure(halfSize.x, halfSize.y, PixelFormat::Depth32F);
    _targets.dbCommonHalf->init();

    _targets.cbPing = std::make_unique<Texture>(
        "ping_color",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbPing->clear(_targetSize.x, _targetSize.y, sceneFormat);
    _targets.cbPing->init();

    _targets.fbPing = std::make_unique<Framebuffer>();
    _targets.fbPing->attachColorDepth(_targets.cbPing, _targets.dbCommon);
    _targets.fbPing->init();

    _targets.cbPingHalf = std::make_unique<Texture>(
        "ping_color_half",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbPingHalf->clear(halfSize.x, halfSize.y, PixelFormat::RGBA8);
    _targets.cbPingHalf->init();

    _targets.fbPingHalf = std::make_unique<Framebuffer>();
    _targets.fbPingHalf->attachColorDepth(_targets.cbPingHalf, _targets.dbCommonHalf);
    _targets.fbPingHalf->init();

    _targets.cbPong = std::make_unique<Texture>(
        "pong_color",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbPong->clear(_targetSize.x, _targetSize.y, sceneFormat);
    _targets.cbPong->init();

    _targets.fbPong = std::make_unique<Framebuffer>();
    _targets.fbPong->attachColorDepth(_targets.cbPong, _targets.dbCommon);
    _targets.fbPong->init();

    _targets.cbPongHalf = std::make_unique<Texture>(
        "pong_color_half",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbPongHalf->clear(halfSize.x, halfSize.y, PixelFormat::RGBA8);
    _targets.cbPongHalf->init();

    _targets.fbPongHalf = std::make_unique<Framebuffer>();
    _targets.fbPongHalf->attachColorDepth(_targets.cbPongHalf, _targets.dbCommonHalf);
    _targets.fbPongHalf->init();

    // Directional light shadows framebuffer

    _targets.dbDirectionalLightShadows = std::make_unique<Texture>(
        "point_light_shadows_color",
        TextureType::TwoDimArray,
        getTextureProperties(TextureUsage::DepthBuffer));
    _targets.dbDirectionalLightShadows->clear(_options.shadowResolution, _options.shadowResolution, PixelFormat::Depth32F, kNumShadowCascades);
    _targets.dbDirectionalLightShadows->init();

    _targets.fbDirLightShadows = std::make_shared<Framebuffer>();
    _targets.fbDirLightShadows->attachDepth(_targets.dbDirectionalLightShadows);
    _targets.fbDirLightShadows->init();

    // Point light shadows framebuffer

    _targets.dbPointLightShadows = std::make_unique<Texture>(
        "directional_light_shadows_color",
        TextureType::CubeMap,
        getTextureProperties(TextureUsage::DepthBuffer));
    _targets.dbPointLightShadows->clear(_options.shadowResolution, _options.shadowResolution, PixelFormat::Depth32F);
    _targets.dbPointLightShadows->init();

    _targets.fbPointLightShadows = std::make_shared<Framebuffer>();
    _targets.fbPointLightShadows->attachDepth(_targets.dbPointLightShadows);
    _targets.fbPointLightShadows->init();

    // G-Buffer framebuffer

    _targets.cbGBufDiffuse = std::make_unique<Texture>(
        "gbuffer_diffuse",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbGBufDiffuse->clear(_targetSize.x, _targetSize.y, PixelFormat::RGBA8);
    _targets.cbGBufDiffuse->init();

    _targets.cbGBufLightmap = std::make_unique<Texture>(
        "gbuffer_lightmap",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbGBufLightmap->clear(_targetSize.x, _targetSize.y, PixelFormat::RGBA8);
    _targets.cbGBufLightmap->init();

    _targets.cbGBufSelfIllum = std::make_unique<Texture>(
        "gbuffer_selfillum",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbGBufSelfIllum->clear(_targetSize.x, _targetSize.y, sceneFormat);
    _targets.cbGBufSelfIllum->init();

    _targets.cbGBufEyeNormal = std::make_unique<Texture>(
        "gbuffer_eyenormal",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbGBufEyeNormal->clear(_targetSize.x, _targetSize.y, PixelFormat::RGBA8); // alpha: roughness (modern lighting)
    _targets.cbGBufEyeNormal->init();

    // Motion vectors, UV units: written by the opaque geometry, the sky filled in by renderVelocity.
    _targets.cbVelocity = std::make_shared<Texture>(
        "velocity_color",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbVelocity->clear(_targetSize.x, _targetSize.y, PixelFormat::RG16F);
    _targets.cbVelocity->init();

    _targets.dbGBuffer = std::make_shared<Texture>(
        "gbuffer_depth",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::DepthBuffer));
    _targets.dbGBuffer->clear(_targetSize.x, _targetSize.y, PixelFormat::Depth32F);
    _targets.dbGBuffer->init();

    _targets.fbOpaqueGeometry = std::make_shared<Framebuffer>();
    _targets.fbOpaqueGeometry->attachColorsDepth(
        {_targets.cbGBufDiffuse,
         _targets.cbGBufEyeNormal,
         _targets.cbGBufLightmap,
         _targets.cbGBufSelfIllum,
         _targets.cbVelocity},
        _targets.dbGBuffer);
    _targets.fbOpaqueGeometry->init();

    // Opaque geometry framebuffer

    _targets.cbDeferredOpaque1 = std::make_unique<Texture>(
        "deferred_opaque_color1",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbDeferredOpaque1->clear(_targetSize.x, _targetSize.y, sceneFormat);
    _targets.cbDeferredOpaque1->init();

    _targets.cbDeferredOpaque2 = std::make_unique<Texture>(
        "deferred_opaque_color2",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbDeferredOpaque2->clear(_targetSize.x, _targetSize.y, sceneFormat);
    _targets.cbDeferredOpaque2->init();

    _targets.fbDeferredCombine = std::make_shared<Framebuffer>();
    _targets.fbDeferredCombine->attachColorsDepth({_targets.cbDeferredOpaque1,
                                                   _targets.cbDeferredOpaque2},
                                                  _targets.dbCommon);
    _targets.fbDeferredCombine->init();

    // Transparent geometry framebuffer

    _targets.cbTransparentGeometry1 = std::make_unique<Texture>(
        "transparent_geometry_color1",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbTransparentGeometry1->clear(_targetSize.x, _targetSize.y, PixelFormat::RGBA16F);
    _targets.cbTransparentGeometry1->init();

    _targets.cbTransparentGeometry2 = std::make_unique<Texture>(
        "transparent_geometry_color2",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbTransparentGeometry2->clear(_targetSize.x, _targetSize.y, PixelFormat::R16F);
    _targets.cbTransparentGeometry2->init();

    _targets.fbTransparentGeometry = std::make_shared<Framebuffer>();
    _targets.fbTransparentGeometry->attachColorsDepth(
        {_targets.cbTransparentGeometry1, _targets.cbTransparentGeometry2},
        _targets.dbCommon);
    _targets.fbTransparentGeometry->init();

    // SSAO framebuffer

    if (_options.ssao) {
        _targets.cbSSAO = std::make_shared<Texture>(
            "ssao_color",
            TextureType::TwoDim,
            getTextureProperties(TextureUsage::ColorBuffer));
        _targets.cbSSAO->clear(halfSize.x, halfSize.y, PixelFormat::R8);
        _targets.cbSSAO->init();

        _targets.fbSSAO = std::make_shared<Framebuffer>();
        _targets.fbSSAO->attachColorDepth(_targets.cbSSAO, _targets.dbCommonHalf);
        _targets.fbSSAO->init();
    }

    // SSR framebuffer

    if (_options.ssr) {
        _targets.cbSSR = std::make_unique<Texture>(
            "ssr_color",
            TextureType::TwoDim,
            getTextureProperties(TextureUsage::ColorBuffer));
        _targets.cbSSR->clear(halfSize.x, halfSize.y, PixelFormat::RGBA8);
        _targets.cbSSR->init();

        _targets.fbSSR = std::make_shared<Framebuffer>();
        _targets.fbSSR->attachColorDepth(_targets.cbSSR, _targets.dbCommonHalf);
        _targets.fbSSR->init();
    }

    // Velocity framebuffer (the sky pass; opaque geometry writes cbVelocity as a G-buffer attachment)

    _targets.fbVelocity = std::make_shared<Framebuffer>();
    _targets.fbVelocity->attachColorDepth(_targets.cbVelocity, nullptr);
    _targets.fbVelocity->init();

    // Bounce light (modern lighting): half-resolution gather and blur, and the lit colour of the previous frame

    if (_options.lighting == 1 && _options.ssgi > 0.0f) {
        _targets.cbGI = std::make_shared<Texture>(
            "gi_color",
            TextureType::TwoDim,
            getTextureProperties(TextureUsage::ColorBuffer));
        _targets.cbGI->clear(halfSize.x, halfSize.y, PixelFormat::RGBA16F);
        _targets.cbGI->init();

        _targets.fbGI = std::make_shared<Framebuffer>();
        _targets.fbGI->attachColorDepth(_targets.cbGI, _targets.dbCommonHalf);
        _targets.fbGI->init();

        _targets.cbGIBlur = std::make_shared<Texture>(
            "gi_blur_color",
            TextureType::TwoDim,
            getTextureProperties(TextureUsage::ColorBuffer));
        _targets.cbGIBlur->clear(halfSize.x, halfSize.y, PixelFormat::RGBA16F);
        _targets.cbGIBlur->init();

        _targets.fbGIBlur = std::make_shared<Framebuffer>();
        _targets.fbGIBlur->attachColorDepth(_targets.cbGIBlur, _targets.dbCommonHalf);
        _targets.fbGIBlur->init();

        _targets.cbGIHistory = std::make_shared<Texture>(
            "gi_history_color",
            TextureType::TwoDim,
            getTextureProperties(TextureUsage::ColorBuffer));
        _targets.cbGIHistory->clear(_targetSize.x, _targetSize.y, PixelFormat::RGBA16F);
        _targets.cbGIHistory->init();

        _targets.fbGIHistory = std::make_shared<Framebuffer>();
        _targets.fbGIHistory->attachColorDepth(_targets.cbGIHistory, nullptr);
        _targets.fbGIHistory->init();
    }

    // Auto-exposure (modern lighting): 64x64 log-luminance mip chain + 1x1 temporal EV history

    if (_options.lighting == 1) {
        auto lumProps = getTextureProperties(TextureUsage::ColorBuffer);
        lumProps.minFilter = Texture::Filtering::LinearMipmapLinear;
        _targets.cbLuminance = std::make_shared<Texture>(
            "luminance_color",
            TextureType::TwoDim,
            lumProps);
        _targets.cbLuminance->clear(kLuminanceSize, kLuminanceSize, PixelFormat::R16F);
        _targets.cbLuminance->init();

        _targets.fbLuminance = std::make_shared<Framebuffer>();
        _targets.fbLuminance->attachColorDepth(_targets.cbLuminance, nullptr);
        _targets.fbLuminance->init();

        auto exposureProps = getTextureProperties(TextureUsage::ColorBuffer);
        exposureProps.minFilter = Texture::Filtering::Nearest;
        exposureProps.magFilter = Texture::Filtering::Nearest;
        _targets.cbAutoExposure = std::make_shared<Texture>(
            "auto_exposure",
            TextureType::TwoDim,
            exposureProps);
        _targets.cbAutoExposure->clear(1, 1, PixelFormat::R16F);
        _targets.cbAutoExposure->init();

        _targets.fbAutoExposure = std::make_shared<Framebuffer>();
        _targets.fbAutoExposure->attachColorDepth(_targets.cbAutoExposure, nullptr);
        _targets.fbAutoExposure->init();

        _targets.cbAutoExposureHistory = std::make_shared<Texture>(
            "auto_exposure_history",
            TextureType::TwoDim,
            exposureProps);
        _targets.cbAutoExposureHistory->clear(1, 1, PixelFormat::R16F);
        _targets.cbAutoExposureHistory->init();

        _targets.fbAutoExposureHistory = std::make_shared<Framebuffer>();
        _targets.fbAutoExposureHistory->attachColorDepth(_targets.cbAutoExposureHistory, nullptr);
        _targets.fbAutoExposureHistory->init();

        _targets.cbTaaHistory = std::make_shared<Texture>(
            "taa_history_color",
            TextureType::TwoDim,
            getTextureProperties(TextureUsage::ColorBuffer));
        _targets.cbTaaHistory->clear(_targetSize.x, _targetSize.y, PixelFormat::RGBA16F);
        _targets.cbTaaHistory->init();

        _targets.fbTaaHistory = std::make_shared<Framebuffer>();
        _targets.fbTaaHistory->attachColorDepth(_targets.cbTaaHistory, nullptr);
        _targets.fbTaaHistory->init();

        auto rtHistoryProps = getTextureProperties(TextureUsage::ColorBuffer);
        rtHistoryProps.minFilter = Texture::Filtering::Nearest;
        rtHistoryProps.magFilter = Texture::Filtering::Nearest;
        _targets.cbRtLitHistory = std::make_shared<Texture>(
            "rt_lit_history",
            TextureType::TwoDim,
            rtHistoryProps);
        _targets.cbRtLitHistory->clear(_targetSize.x, _targetSize.y, PixelFormat::RGBA16F);
        _targets.cbRtLitHistory->init();

        _targets.fbRtLitHistory = std::make_shared<Framebuffer>();
        _targets.fbRtLitHistory->attachColorDepth(_targets.cbRtLitHistory, nullptr);
        _targets.fbRtLitHistory->init();
    }

    // Output framebuffer

    _targets.cbOutput = std::make_unique<Texture>(
        "output_color",
        TextureType::TwoDim,
        getTextureProperties(TextureUsage::ColorBuffer));
    _targets.cbOutput->clear(_targetSize.x, _targetSize.y, PixelFormat::RGBA8);
    _targets.cbOutput->init();

    _targets.fbOutput = std::make_unique<Framebuffer>();
    _targets.fbOutput->attachColorDepth(_targets.cbOutput, _targets.dbCommon);
    _targets.fbOutput->init();
}

void PBRRenderPipeline::applyBloom(Texture &scene, Framebuffer &destination, float threshold, float intensity) {
    auto halfSize = detail::halfResolutionSize(_targetSize);

    auto &extract = _shaderRegistry.get(ShaderProgramId::postBloomExtract);
    _context.useProgram(extract);
    extract.setUniform("uBloomThreshold", clampBloomThreshold(threshold));
    _context.bindDrawFramebuffer(*_targets.fbPingHalf, {0});
    _context.bindTexture(scene);
    _context.withViewport(glm::ivec4(0, 0, halfSize), [this]() {
        _context.clearColorDepth();
        _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
    });

    applyGaussianBlur(*_targets.cbPingHalf, *_targets.fbPongHalf, halfSize, GaussianBlurParams {false, true});
    applyGaussianBlur(*_targets.cbPongHalf, *_targets.fbPingHalf, halfSize, GaussianBlurParams {true, true});

    auto &combine = _shaderRegistry.get(ShaderProgramId::postBloomCombine);
    _context.useProgram(combine);
    combine.setUniform("sBloomTex", 1);
    combine.setUniform("uBloomIntensity", clampBloomIntensity(intensity));
    _context.bindDrawFramebuffer(destination, {0});
    _context.bindTexture(scene, TextureUnits::mainTex);
    _context.bindTexture(*_targets.cbPingHalf, 1);
    _context.withViewport(glm::ivec4(0, 0, _targetSize), [this]() {
        _context.clearColorDepth();
        _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
    });
}

void PBRRenderPipeline::applyAdaptiveSharpen(Texture &scene, Framebuffer &destination) {
    auto size = _targetSize;
    _uniforms.setScreenEffect([&size](auto &se) {
        se.screenResolution = glm::vec2(size);
        se.screenResolutionRcp = 1.0f / se.screenResolution;
    });
    _context.useProgram(_shaderRegistry.get(ShaderProgramId::postSharpenAdaptive));
    _context.bindDrawFramebuffer(destination, {0});
    _context.bindTexture(scene);
    _context.withViewport(glm::ivec4(0, 0, size), [this]() {
        _context.clearColorDepth();
        _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
    });
}

void PBRRenderPipeline::initSSAOSamples() {
    _uniforms.setScreenEffect([](auto &screenEffect) {
        for (int i = 0; i < kNumSSAOSamples; ++i) {
            float scale = i / static_cast<float>(kNumSSAOSamples);
            scale = glm::mix(0.1f, 1.0f, scale * scale);
            auto sample = glm::vec3(randomFloat(-1.0f, 1.0f), randomFloat(-1.0f, 1.0f), randomFloat(0.0f, 1.0f));
            sample = glm::normalize(sample);
            sample *= scale;
            screenEffect.ssaoSamples[i] = glm::vec4(std::move(sample), 0.0f);
        }
    });
}

Texture &PBRRenderPipeline::render(const FrameEffects &effects) {
    auto pass = PBRRenderPass {_options,
                               _context,
                               _shaderRegistry,
                               _statistic,
                               _meshRegistry,
                               _pbrTextures,
                               _textureRegistry,
                               _uniforms,
                               _materialOverrides};

    auto &dlaa = Dlaa::instance();
    glm::ivec4 screenRect {0, 0, _targetSize.x, _targetSize.y};
    _context.withViewport(screenRect, [this, &pass, &screenRect, &effects, &dlaa]() {
        // Shadows pass
        if (_passCallbacks.count(RenderPassName::DirLightShadowsPass) > 0) {
            beginDirLightShadowsPass();
            _passCallbacks.at(RenderPassName::DirLightShadowsPass)(pass);
            endDirLightShadowsPass();
        } else if (_passCallbacks.count(RenderPassName::PointLightShadows) > 0) {
            beginPointLightShadowsPass();
            _passCallbacks.at(RenderPassName::PointLightShadows)(pass);
            endPointLightShadowsPass();
        }

        // Opaque geometry pass
        beginOpaqueGeometryPass();
        if (_passCallbacks.count(RenderPassName::OpaqueGeometry) > 0) {
            _passCallbacks.at(RenderPassName::OpaqueGeometry)(pass);
        }
        endOpaqueGeometryPass();
        renderVelocity();
        if (_options.ssao || _options.ssr) {
            auto halfSize = detail::halfResolutionSize(_targetSize);
            if (_options.ssao) {
                renderSSAO(kSSAOSampleRadius, kSSAOBias);
                applyBoxBlur(*_targets.cbSSAO, *_targets.fbPingHalf, halfSize);
                _context.blitFramebuffer(
                    *_targets.fbPingHalf,
                    *_targets.fbSSAO,
                    glm::ivec4(0, 0, halfSize),
                    glm::ivec4(0, 0, halfSize));
            }
            if (_options.ssr) {
                renderSSR(kSSRBias, kSSRPixelStride, kSSRMaxSteps);
                applyGaussianBlur(
                    *_targets.cbSSR,
                    *_targets.fbPingHalf,
                    halfSize,
                    GaussianBlurParams {false, true});
                applyGaussianBlur(
                    *_targets.cbPingHalf,
                    *_targets.fbSSR,
                    halfSize,
                    GaussianBlurParams {true, true});
            }
        }

        if (giActive()) {
            renderSSGI();
        }

        auto rtResult = (_options.lighting == 1 && effects.rtShadows && RtShadows::instance().frameActive(_targetSize))
                            ? applyRtEffects(RtShadows::instance(), *effects.rtShadows)
                            : RtEvaluateResult {};
        _rtShadowsActive = rtResult.shadowsTraced;
        _rtReflectionsActive = rtResult.reflectionsTraced;
        _rtShadowLightIndices = _rtShadowsActive ? rtShadowLightIndices(effects.rtShadows->lights) : glm::vec4(-1.0f);

        // Blur highlights
        combineOpaqueGeometry(effects.clearColor);
        if (_options.lighting == 1 && effects.rtShadows && effects.rtShadows->reflections) {
            captureRtLitHistory(*effects.rtShadows);
        } else {
            _rtLitHistoryValid = false;
        }
        // A pipeline rebuild or a frame without bounce light leaves no history behind.
        _giHistoryValid = giActive();
        if (_giHistoryValid) {
            _context.blitFramebuffer(*_targets.fbDeferredCombine, *_targets.fbGIHistory, screenRect, screenRect);
        }
        applyGaussianBlur(
            *_targets.cbDeferredOpaque2,
            *_targets.fbPing,
            _targetSize,
            GaussianBlurParams {false, true});
        applyGaussianBlur(
            *_targets.cbPing,
            *_targets.fbPong,
            _targetSize,
            GaussianBlurParams {true, true});
        _context.blitFramebuffer(
            *_targets.fbPong,
            *_targets.fbDeferredCombine,
            screenRect, screenRect,
            0, 1);

        // Blit opaque geometry depth into transparent geometry
        _context.blitFramebuffer(*_targets.fbOpaqueGeometry,
                                 *_targets.fbTransparentGeometry,
                                 screenRect, screenRect,
                                 0, 0,
                                 FramebufferBlitFlags::depth);

        // Blended model meshes write their depth first, so that what they
        // cover stays hidden when they are blended
        if (_passCallbacks.count(RenderPassName::BlendedGeometryDepth) > 0) {
            _context.bindDrawFramebuffer(*_targets.fbTransparentGeometry, {});
            _passCallbacks.at(RenderPassName::BlendedGeometryDepth)(pass);
        }

        // Transparent geometry pass
        beginTransparentGeometryPass();
        if (_passCallbacks.count(RenderPassName::TransparentGeometry) > 0) {
            _passCallbacks.at(RenderPassName::TransparentGeometry)(pass);
        }
        endTransparentGeometryPass();
        blendTransparentGeometry();
        // DLAA or TAA works on the linear HDR frame, before tone mapping; the world scene's
        // jitter and camera were set when the frame began. FXAA gives way to either.
        const bool dlaaOn = _options.lighting == 1 && dlaa.frameActive(_targetSize);
        const bool taaOn = _options.lighting == 1 && _options.taa && effects.taa && !dlaaOn;
        if (dlaaOn) {
            applyDLAA(dlaa);
            _taaHistoryValid = false;
            _hasPrevCamera = false;
        } else if (taaOn) {
            applyTAA();
        } else {
            _taaHistoryValid = false;
            _hasPrevCamera = false;
        }
        if (_options.lighting == 1) {
            if (_options.autoExposure) {
                computeAutoExposure(effects.deltaTime);
            } else {
                _exposureHistoryValid = false;
            }
            toneMap();
        }

        // Post-processing pass
        beginPostProcessingPass();
        if (_passCallbacks.count(RenderPassName::PostProcessing) > 0) {
            _passCallbacks.at(RenderPassName::PostProcessing)(pass);
        }
        endPostProcessingPass();
        auto bloom = _options.pbr && _options.bloom;
        auto route = detail::PBRPostProcessingRoute(bloom);
        Texture *workingColor = _targets.cbOutput.get();
        auto framebufferForTarget = [this](detail::PBRPostProcessingTarget target) -> Framebuffer & {
            switch (target) {
            case detail::PBRPostProcessingTarget::ping:
                return *_targets.fbPing;
            case detail::PBRPostProcessingTarget::pong:
                return *_targets.fbPong;
            case detail::PBRPostProcessingTarget::output:
                return *_targets.fbOutput;
            }
            throw std::logic_error("Unknown PBR post-processing target");
        };
        auto textureForTarget = [this](detail::PBRPostProcessingTarget target) -> Texture & {
            switch (target) {
            case detail::PBRPostProcessingTarget::ping:
                return *_targets.cbPing;
            case detail::PBRPostProcessingTarget::pong:
                return *_targets.cbPong;
            case detail::PBRPostProcessingTarget::output:
                return *_targets.cbOutput;
            }
            throw std::logic_error("Unknown PBR post-processing target");
        };

        if (bloom) {
            applyBloom(*workingColor, *_targets.fbPing, _options.bloomThreshold, _options.bloomIntensity);
            workingColor = _targets.cbPing.get();
        }
        if (_options.fxaa && !taaOn && !dlaaOn) {
            auto target = route.nextTarget();
            applyFXAA(*workingColor, framebufferForTarget(target), _targetSize);
            route.completeEffectPass();
            workingColor = &textureForTarget(route.workingTarget());
        }
        if (_options.sharpen) {
            auto target = route.nextTarget();
            applyAdaptiveSharpen(*workingColor, framebufferForTarget(target));
            route.completeEffectPass();
            workingColor = &textureForTarget(route.workingTarget());
        }
        if (route.needsFinalBlit()) {
            auto sourceTarget = route.workingTarget();
            _context.blitFramebuffer(
                framebufferForTarget(sourceTarget),
                *_targets.fbOutput,
                screenRect, screenRect);
        }
        applySpeedBlur(effects, *_targets.fbOutput, *_targets.cbOutput, *_targets.fbPing);
        applyDistortionOverlays(effects, *_targets.fbOutput, *_targets.cbOutput, *_targets.fbPing);
        applyVideoEffect(effects, *_targets.fbOutput, *_targets.cbOutput, *_targets.fbPing);
        if (_options.debugVelocity) {
            drawVelocity(*_targets.fbOutput, kVelocityDebugGain);
        }

        // Draw debug elements (lines, points, etc.)
        beginDebugPass();
        if (_passCallbacks.count(RenderPassName::Debug) > 0) {
            _passCallbacks.at(RenderPassName::Debug)(pass);
        }
        endDebugPass();

        _context.resetDrawFramebuffer();
    });
    dlaa.endFrame();
    if (effects.rtShadows) {
        RtShadows::instance().endFrame();
    }

    return *_targets.cbOutput;
}

void PBRRenderPipeline::beginDirLightShadowsPass() {
    _context.pushViewport(glm::ivec4(0, 0, _options.shadowResolution, _options.shadowResolution));
    _context.bindDrawFramebuffer(*_targets.fbDirLightShadows);
    _context.clearDepth();
}

void PBRRenderPipeline::endDirLightShadowsPass() {
    _context.popViewport();
}

void PBRRenderPipeline::beginPointLightShadowsPass() {
    _context.pushViewport(glm::ivec4(0, 0, _options.shadowResolution, _options.shadowResolution));
    _context.bindDrawFramebuffer(*_targets.fbPointLightShadows);
    _context.clearDepth();
}

void PBRRenderPipeline::endPointLightShadowsPass() {
    _context.popViewport();
}

void PBRRenderPipeline::beginOpaqueGeometryPass() {
    auto &opaqueModel = _shaderRegistry.get(ShaderProgramId::pbrOpaqueModel);
    _context.useProgram(opaqueModel);
    opaqueModel.setUniform("uMaterialDetail", _options.materialDetail);
    opaqueModel.setUniform("uParallax", _options.parallax);
    _uniforms.setGlobals([this](auto &globals) {
        if (!_hasPrevViewProjection) {
            _prevViewProjection = globals.cameraViewProjection;
            _hasPrevViewProjection = true;
        }
        globals.prevViewProjection = _prevViewProjection;
        _currCameraPos = glm::vec3(globals.cameraPosition);
        _currCameraForward = -glm::vec3(globals.view[0][2], globals.view[1][2], globals.view[2][2]);
        _hasCurrCamera = true;
    });
    _context.bindDrawFramebuffer(*_targets.fbOpaqueGeometry, {0, 1, 2, 3, 4});
    _context.clearColorDepth();
}

void PBRRenderPipeline::endOpaqueGeometryPass() {
}

void PBRRenderPipeline::renderSSAO(float sampleRadius, float bias) {
    auto size = detail::halfResolutionSize(_targetSize);
    _uniforms.setScreenEffect([&size, &sampleRadius, &bias](auto &se) {
        se.screenResolution = glm::vec2(size);
        se.screenResolutionRcp = 1.0f / se.screenResolution;
        se.ssaoSampleRadius = sampleRadius;
        se.ssaoBias = bias;
    });
    _context.bindDrawFramebuffer(*_targets.fbSSAO, {0});
    _context.useProgram(_shaderRegistry.get(ShaderProgramId::pbrSSAO));
    _context.bindTexture(*_targets.dbGBuffer, TextureUnits::gBufDepth);
    _context.bindTexture(*_targets.cbGBufEyeNormal, TextureUnits::gBufEyeNormal);
    _context.bindTexture(*_textureRegistry.get(TextureName::noiseRg), TextureUnits::noise);
    _context.withViewport(glm::ivec4(0, 0, size.x, size.y), [this]() {
        _context.clearColorDepth();
        _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
    });
}

void PBRRenderPipeline::renderSSR(float bias, float pixelStride, float maxSteps) {
    auto size = detail::halfResolutionSize(_targetSize);
    _uniforms.setScreenEffect([&](auto &se) {
        se.screenResolution = glm::vec2(size);
        se.screenResolutionRcp = 1.0f / se.screenResolution;
        se.ssrBias = bias;
        se.ssrPixelStride = pixelStride;
        se.ssrMaxSteps = maxSteps;
    });
    _context.bindDrawFramebuffer(*_targets.fbSSR, {0});
    _context.useProgram(_shaderRegistry.get(ShaderProgramId::pbrSSR));
    _context.bindTexture(*_targets.cbGBufDiffuse);
    _context.bindTexture(*_targets.cbGBufLightmap, TextureUnits::lightmap);
    _context.bindTexture(*_targets.dbGBuffer, TextureUnits::gBufDepth);
    _context.bindTexture(*_targets.cbGBufEyeNormal, TextureUnits::gBufEyeNormal);
    _context.withViewport(glm::ivec4(0, 0, size.x, size.y), [this]() {
        _context.clearColorDepth();
        _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
    });
}

// Opaque geometry writes its own motion vectors. Whatever it leaves at depth 1 (sky, background) gets the camera's
// motion here.
// shortcut: transparent and blended geometry, particles and the debug pass keep the vector of the opaque surface
// behind them; upgrade when an upscaler needs a vector for them (separate reactive mask or a velocity-writing OIT pass).
void PBRRenderPipeline::renderVelocity() {
    _uniforms.setScreenEffect([this](auto &se) {
        se.viewProjectionInv = glm::inverse(se.viewProjection);
        se.prevViewProjection = _prevViewProjection;
        _prevViewProjection = se.viewProjection;
    });
    _context.bindDrawFramebuffer(*_targets.fbVelocity, {0});
    _context.useProgram(_shaderRegistry.get(ShaderProgramId::pbrVelocity));
    _context.bindTexture(*_targets.dbGBuffer, TextureUnits::gBufDepth);
    _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
}

// Copies the HDR frame, the opaque depth and the motion vectors into the images shared with the
// upscaler, lets it run, and puts its result back where tone mapping reads. Any failure leaves the
// frame as it was and DLAA switched off.
void PBRRenderPipeline::applyDLAA(Dlaa &dlaa) {
    // The shared framebuffers are bound behind the context's back.
    _context.resetDrawFramebuffer();
    _context.resetReadFramebuffer();
    dlaa.bindInputs();
    _context.useProgram(_shaderRegistry.get(ShaderProgramId::pbrDlaaPrep));
    _context.bindTexture(*_targets.cbPong);
    _context.bindTexture(*_targets.dbGBuffer, TextureUnits::gBufDepth);
    _context.bindTexture(*_targets.cbVelocity, TextureUnits::velocity);
    _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
    if (dlaa.evaluate()) {
        _context.bindDrawFramebuffer(*_targets.fbPong, {0});
        dlaa.resolve();
    }
    _context.resetDrawFramebuffer();
    _context.resetReadFramebuffer();
}

// Copies the opaque depth, eye normals, and optional previous-frame lit history into the images shared with the RT pass
// and evaluates shadows/reflections.
RtEvaluateResult PBRRenderPipeline::applyRtEffects(RtShadows &rtShadows, const RtShadowInputs &inputs) {
    // The shared framebuffer is bound behind the context's back; the combine binds its own next.
    const bool cut = !_rtHasPrevCamera || !_hasCurrCamera ||
                     isCameraCut(_rtPrevCameraPos, _currCameraPos, _rtPrevCameraForward, _currCameraForward);
    const bool hasHistory = inputs.reflections && _rtLitHistoryValid && _targets.cbRtLitHistory && !cut;
    _context.resetDrawFramebuffer();
    _context.resetReadFramebuffer();
    rtShadows.bindInputs(inputs.reflections);
    auto &prog = _shaderRegistry.get(ShaderProgramId::pbrRtInputs);
    _context.useProgram(prog);
    prog.setUniform("uHasLitHistory", hasHistory ? 1.0f : 0.0f);
    _context.bindTexture(*_targets.dbGBuffer, TextureUnits::gBufDepth);
    _context.bindTexture(*_targets.cbGBufEyeNormal, TextureUnits::gBufEyeNormal);
    if (hasHistory) {
        _context.bindTexture(*_targets.cbRtLitHistory, TextureUnits::giHistory);
    }
    _meshRegistry.get(MeshName::quadNDC).draw(_statistic);

    RtReflectionParams refl;
    refl.enabled = inputs.reflections;
    refl.hasLitHistory = hasHistory;
    refl.cameraPos = inputs.cameraPos;
    refl.worldAmbient = inputs.worldAmbient;
    refl.prevView = _rtPrevView;
    refl.prevViewProj = _rtPrevViewProj;
    return rtShadows.evaluateFrame(inputs.viewInv, inputs.viewProjInv, _rtFrameIndex++,
                                   inputs.lights, inputs.staticMeshes, inputs.dynamicMeshes, refl);
}

void PBRRenderPipeline::captureRtLitHistory(const RtShadowInputs &inputs) {
    if (!_targets.fbRtLitHistory || !_targets.cbRtLitHistory) {
        _rtLitHistoryValid = false;
        return;
    }
    _context.bindDrawFramebuffer(*_targets.fbRtLitHistory, {0});
    _context.useProgram(_shaderRegistry.get(ShaderProgramId::pbrRtHistory));
    _context.bindTexture(*_targets.cbDeferredOpaque1, TextureUnits::mainTex);
    _context.bindTexture(*_targets.dbGBuffer, TextureUnits::gBufDepth);
    _context.clearColor();
    _meshRegistry.get(MeshName::quadNDC).draw(_statistic);

    _rtPrevView = inputs.view;
    _rtPrevViewProj = inputs.viewProj;
    _rtLitHistoryValid = true;
    if (_hasCurrCamera) {
        _rtPrevCameraPos = _currCameraPos;
        _rtPrevCameraForward = _currCameraForward;
        _rtHasPrevCamera = true;
    }
}

void PBRRenderPipeline::applyTAA() {
    if (!_targets.cbTaaHistory || !_targets.fbTaaHistory) {
        return;
    }
    const bool historyValid = _taaHistoryValid && _hasPrevCamera && _hasCurrCamera &&
                              !isCameraCut(_prevCameraPos, _currCameraPos, _prevCameraForward, _currCameraForward);
    _context.withDepthTestMode(DepthTestMode::None, [this, historyValid]() {
        auto &taa = _shaderRegistry.get(ShaderProgramId::pbrTaa);
        _context.useProgram(taa);
        taa.setUniform("uHistoryValid", historyValid ? 1.0f : 0.0f);
        _context.bindDrawFramebuffer(*_targets.fbPing, {0});
        _context.bindTexture(*_targets.cbPong);
        _context.bindTexture(*_targets.cbVelocity, TextureUnits::velocity);
        _context.bindTexture(*_targets.cbTaaHistory, TextureUnits::taaHistory);
        _context.clearColor();
        _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
    });
    const glm::ivec4 screenRect {0, 0, _targetSize.x, _targetSize.y};
    _context.blitFramebuffer(*_targets.fbPing, *_targets.fbPong, screenRect, screenRect);
    _context.blitFramebuffer(*_targets.fbPing, *_targets.fbTaaHistory, screenRect, screenRect);
    _taaHistoryValid = true;
    if (_hasCurrCamera) {
        _prevCameraPos = _currCameraPos;
        _prevCameraForward = _currCameraForward;
        _hasPrevCamera = true;
    }
}

void PBRRenderPipeline::drawVelocity(Framebuffer &dst, float debugGain) {
    _uniforms.setScreenEffect([debugGain](auto &se) {
        se.velocityDebugGain = debugGain;
    });
    _context.bindDrawFramebuffer(dst, {0});
    _context.useProgram(_shaderRegistry.get(ShaderProgramId::pbrVelocityDebug));
    _context.bindTexture(*_targets.cbVelocity, TextureUnits::velocity);
    _context.clearColorDepth();
    _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
}

bool PBRRenderPipeline::giActive() const {
    return _options.lighting == 1 && _options.ssgi > 0.0f && _targets.cbGI;
}

// One diffuse bounce at half resolution: a short hemisphere ray march over the G-buffer that picks up the
// previous frame's lit colour where it hits, then a depth and normal aware blur. The combine upsamples it.
// shortcut: no previous-frame depth, so a surface that was hidden last frame can lend the colour of whatever
// covered it; upgrade with a depth history if bleed from disocclusions shows.
void PBRRenderPipeline::renderSSGI() {
    auto size = _targetSize / 2;

    auto &gather = _shaderRegistry.get(ShaderProgramId::pbrSSGI);
    _context.useProgram(gather);
    gather.setUniform("uGIHistoryValid", _giHistoryValid ? 1.0f : 0.0f);
    _context.bindDrawFramebuffer(*_targets.fbGI, {0});
    _context.bindTexture(*_targets.dbGBuffer, TextureUnits::gBufDepth);
    _context.bindTexture(*_targets.cbGBufEyeNormal, TextureUnits::gBufEyeNormal);
    _context.bindTexture(*_targets.cbVelocity, TextureUnits::velocity);
    _context.bindTexture(*_targets.cbGIHistory, TextureUnits::giHistory);
    _context.withViewport(glm::ivec4(0, 0, size.x, size.y), [this]() {
        _context.clearColorDepth();
        _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
    });

    _context.useProgram(_shaderRegistry.get(ShaderProgramId::pbrSSGIBlur));
    _context.bindDrawFramebuffer(*_targets.fbGIBlur, {0});
    _context.bindTexture(*_targets.cbGI, TextureUnits::gi);
    _context.withViewport(glm::ivec4(0, 0, size.x, size.y), [this]() {
        _context.clearColorDepth();
        _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
    });
}

// The combine leaves the pixels where no geometry is drawn, which keep the
// clear colour and no hilight.
void PBRRenderPipeline::combineOpaqueGeometry(const glm::vec3 &clearColor) {
    auto &combine = _shaderRegistry.get(ShaderProgramId::pbrCombine);
    _context.useProgram(combine);
    combine.setUniform("uBakedLightStrength", _options.bakedLightStrength);
    if (_options.lighting == 1) {
        combine.setUniform("uSSGI", giActive() ? _options.ssgi : 0.0f);
        combine.setUniform("uContactShadows", _options.contactShadows ? 1.0f : 0.0f);
        combine.setUniform("uSubsurface", _options.subsurface);
        combine.setUniform("uRTShadowsEnabled", _rtShadowsActive ? 1.0f : 0.0f);
        combine.setUniform("uRTShadowLightIndices", _rtShadowLightIndices);
        combine.setUniform("uRTReflectionsEnabled", _rtReflectionsActive ? 1.0f : 0.0f);
    }
    _context.bindDrawFramebuffer(*_targets.fbDeferredCombine, {0, 1});
    _context.bindTexture(*_targets.cbGBufDiffuse);
    _context.bindTexture(*_targets.cbGBufLightmap, TextureUnits::lightmap);
    _context.bindTexture(*_targets.cbGBufSelfIllum, TextureUnits::gBufSelfIllum);
    _context.bindTexture(*_targets.dbGBuffer, TextureUnits::gBufDepth);
    _context.bindTexture(*_targets.cbGBufEyeNormal, TextureUnits::gBufEyeNormal);
    _context.bindTexture(*_targets.dbDirectionalLightShadows, TextureUnits::shadowMapArray);
    _context.bindTexture(*_targets.dbPointLightShadows, TextureUnits::shadowMapCube);
    _context.bindTexture(_pbrTextures.brdf(), TextureUnits::brdfLUT);
    _context.bindTexture(_pbrTextures.irradianceMapArray(), TextureUnits::irradianceMapArray);
    _context.bindTexture(_pbrTextures.prefilteredEnvMapArray(), TextureUnits::prefilteredEnvMapArray);
    if (_options.ssao) {
        _context.bindTexture(*_targets.cbSSAO, TextureUnits::ssao);
    }
    if (_options.ssr) {
        _context.bindTexture(*_targets.cbSSR, TextureUnits::ssr);
    }
    if (giActive()) {
        _context.bindTexture(*_targets.cbGIBlur, TextureUnits::gi);
    }
    if (_rtShadowsActive) {
        _context.bindTexture2DGL(RtShadows::instance().shadowTextureGL(), TextureUnits::rtShadows);
    }
    if (_rtReflectionsActive) {
        _context.bindTexture2DGL(RtShadows::instance().reflectionTextureGL(), TextureUnits::rtReflections);
    }
    _context.clearColorDepth();
    _context.bindDrawFramebuffer(*_targets.fbDeferredCombine, {0});
    _context.clearColor(glm::vec4(clearColor, 0.0f));
    _context.bindDrawFramebuffer(*_targets.fbDeferredCombine, {0, 1});
    _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
}

void PBRRenderPipeline::beginTransparentGeometryPass() {
    _context.bindDrawFramebuffer(*_targets.fbTransparentGeometry, {0, 1});
    _context.clearColor({0.0f, 0.0f, 0.0f, 1.0f});
    if (_options.lighting == 1) {
        _context.bindTexture(*_targets.dbGBuffer, TextureUnits::gBufDepth);
    }
    _context.pushBlendMode(BlendMode::OIT_Transparent);
    _context.pushDepthMask(false);
}

void PBRRenderPipeline::endTransparentGeometryPass() {
    _context.popDepthMask();
    _context.popBlendMode();
}

void PBRRenderPipeline::blendTransparentGeometry() {
    _context.useProgram(_shaderRegistry.get(ShaderProgramId::oitBlend));
    // Modern lighting blends in linear HDR into the pong target, which is free
    // by now, and tone maps from there into the output.
    _context.bindDrawFramebuffer(_options.lighting == 1 ? *_targets.fbPong : *_targets.fbOutput, {0});
    _context.bindTexture(*_targets.cbDeferredOpaque1);
    _context.bindTexture(*_targets.cbDeferredOpaque2, TextureUnits::hilights);
    _context.bindTexture(*_targets.cbTransparentGeometry1, TextureUnits::oitAccum);
    _context.bindTexture(*_targets.cbTransparentGeometry2, TextureUnits::oitRevealage);
    _context.clearColorDepth();
    _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
}

void PBRRenderPipeline::computeAutoExposure(float deltaTime) {
    if (!_targets.fbLuminance || !_targets.fbAutoExposure || !_targets.fbAutoExposureHistory) {
        return;
    }
    _context.withDepthTestMode(DepthTestMode::None, [this, deltaTime]() {
        _context.useProgram(_shaderRegistry.get(ShaderProgramId::pbrLogLuminance));
        _context.bindDrawFramebuffer(*_targets.fbLuminance, {0});
        _context.bindTexture(*_targets.cbPong);
        _context.withViewport(glm::ivec4(0, 0, kLuminanceSize, kLuminanceSize), [this]() {
            _context.clearColor();
            _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
        });

        _context.bindTexture(*_targets.cbLuminance);
        _targets.cbLuminance->generateMipmaps();

        auto &adapt = _shaderRegistry.get(ShaderProgramId::pbrAutoExposure);
        _context.useProgram(adapt);
        adapt.setUniform("uDeltaTime", _exposureHistoryValid ? std::max(0.0f, deltaTime) : 0.0f);
        _context.bindDrawFramebuffer(*_targets.fbAutoExposure, {0});
        _context.bindTexture(*_targets.cbLuminance);
        _context.bindTexture(*_targets.cbAutoExposureHistory, TextureUnits::autoExposure);
        _context.withViewport(glm::ivec4(0, 0, 1, 1), [this]() {
            _context.clearColor();
            _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
        });

        const glm::ivec4 oneByOne {0, 0, 1, 1};
        _context.blitFramebuffer(*_targets.fbAutoExposure, *_targets.fbAutoExposureHistory, oneByOne, oneByOne);
        _exposureHistoryValid = true;
    });
}

// Tone mapping is the single point where linear HDR becomes the gamma-encoded
// LDR image: everything after it (lens flares, FXAA, sharpen, video effects)
// works on the display image as it does with classic lighting.
void PBRRenderPipeline::toneMap() {
    _uniforms.setScreenEffect([this](auto &se) {
        se.exposure = _options.exposure;
        se.autoExposureEnabled = _options.autoExposure && _targets.cbAutoExposure ? 1.0f : 0.0f;
    });
    _context.useProgram(_shaderRegistry.get(ShaderProgramId::pbrTonemap));
    _context.bindDrawFramebuffer(*_targets.fbOutput, {0});
    _context.bindTexture(*_targets.cbPong);
    if (_options.autoExposure && _targets.cbAutoExposure) {
        _context.bindTexture(*_targets.cbAutoExposure, TextureUnits::autoExposure);
    }
    _context.clearColorDepth();
    _meshRegistry.get(MeshName::quadNDC).draw(_statistic);
}

void PBRRenderPipeline::beginPostProcessingPass() {
    _context.bindDrawFramebuffer(*_targets.fbOutput, {0});
}

void PBRRenderPipeline::endPostProcessingPass() {
}

void PBRRenderPipeline::beginDebugPass() {
    _context.bindDrawFramebuffer(*_targets.fbOutput, {0});
    _context.clearDepth();
}

void PBRRenderPipeline::endDebugPass() {
}

} // namespace scene

} // namespace reone
