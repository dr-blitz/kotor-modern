#include "u_globals.glsl"
#include "u_locals.glsl"

#include "i_gamma.glsl"
#include "i_gbuf.glsl"
#include "i_hash.glsl"
#include "i_hashedalpha.glsl"
#include "i_math.glsl"
#include "i_normalmap.glsl"
#include "i_luma.glsl"
#include "i_material.glsl"
#include "i_velocity.glsl"

#include "i_envmap.glsl"

uniform sampler2D sMainTex;
uniform sampler2DArray sMainTexArray;
uniform sampler2D sLightmap;
uniform sampler2D sEnvMap;
uniform sampler2D sNormalMap;
uniform sampler2DArray sBumpMapArray;
uniform samplerCube sEnvMapCube;
#ifdef R_LIGHTING_MODERN
uniform float uMaterialDetail;
uniform float uParallax;
#endif

in vec4 fragPos;
in vec4 fragPosWorld;
in vec3 fragNormalWorld;
in vec2 fragUV1;
in vec2 fragUV2;
in mat3 fragTBN;
in vec4 fragClip;
in vec4 fragPrevClip;

layout(location = 0) out vec4 fragDiffuseColor;
layout(location = 1) out vec4 fragEyeNormal;
layout(location = 2) out vec4 fragLightmapColor;
layout(location = 3) out vec4 fragSelfIllumColor;
layout(location = 4) out vec2 fragVelocity;

vec3 getNormal(vec2 uv) {
    if (isFeatureEnabled(FEATURE_NORMALMAP)) {
        return normalFromNormalMap(sNormalMap, uv, fragTBN);
    } else if (isFeatureEnabled(FEATURE_BUMPMAP)) {
        return normalFromBumpMap(sBumpMapArray, uv, fragTBN);
    } else {
        return normalize(fragNormalWorld);
    }
}

#ifdef R_LIGHTING_MODERN
const int POM_STEPS = 8;      // mirrors kPomSteps in graphics/surfacedetail.h
const float POM_DEPTH = 0.06; // world units at parallax 1
const float POM_MIN_NDOTV = 0.25;

float pomHeight(vec2 uv) {
    vec3 coarse = isFeatureEnabled(FEATURE_MAINTEXARRAY) ? textureLod(sMainTexArray, vec3(uv, uMainTexFrame), 2.0).rgb : textureLod(sMainTex, uv, 2.0).rgb;
    return rgbToLuma(coarse);
}

// Parallax occlusion mapping without a tangent frame: the in-plane part of the view vector is carried to UV space
// with the same dFdx/dFdy basis detailNormal() uses, then the height field (blurred diffuse luma) is marched in
// fixed steps and the crossing is refined linearly. No jitter, so a still frame never shows hatching.
vec2 parallaxUV(vec2 uv, float depth) {
    vec3 N = normalize(fragNormalWorld);
    vec3 V = normalize(uCameraPosition.xyz - fragPosWorld.xyz);
    vec3 dpdx = dFdx(fragPosWorld.xyz);
    vec3 dpdy = dFdy(fragPosWorld.xyz);
    vec2 duvdx = dFdx(uv);
    vec2 duvdy = dFdy(uv);
    vec3 r1 = cross(dpdy, N);
    vec3 r2 = cross(N, dpdx);
    float det = dot(dpdx, r1);
    if (abs(det) < 1e-12) {
        return uv;
    }
    vec3 w = V - N * dot(V, N);
    vec2 uvPerDepth = (dot(w, r1) * duvdx + dot(w, r2) * duvdy) / det / max(dot(V, N), POM_MIN_NDOTV);
    // Marching down from the top of the height field, the sample point slides away from the viewer.
    vec2 uvPerT = -uvPerDepth * depth;
    float prevT = 0.0;
    float prevDiff = pomHeight(uv) - 1.0;
    float hit = 1.0;
    for (int i = 1; i <= POM_STEPS; ++i) {
        float t = float(i) / float(POM_STEPS);
        float diff = t + pomHeight(uv + uvPerT * t) - 1.0;
        if (diff >= 0.0) {
            hit = prevT + (t - prevT) * (-prevDiff) / max(diff - prevDiff, 1e-6);
            break;
        }
        prevT = t;
        prevDiff = diff;
    }
    return uv + uvPerT * hit;
}
#endif

void main() {
    vec2 uv = vec2(uUV * vec3(fragUV1, 1.0));
#ifdef R_LIGHTING_MODERN
    // Plain textures have no normal map: relief comes from the diffuse luminance (detail normal and parallax),
    // faded out where the texture is minified (it would shimmer), only on level geometry (FEATURE_RELIEF: rooms and
    // placeables; on creatures it turns painted faces into noise and shifts hair cut-outs), never on water or
    // alpha-tested surfaces.
    bool relief = (uMaterialDetail > 0.0 || uParallax > 0.0) && isFeatureEnabled(FEATURE_RELIEF) &&
                  !isFeatureEnabled(FEATURE_NORMALMAP | FEATURE_BUMPMAP | FEATURE_WATER | FEATURE_HASHEDALPHATEST | FEATURE_SABER);
    float fade = 0.0;
    vec2 gradX = dFdx(uv);
    vec2 gradY = dFdy(uv);
    vec2 uvMain = uv;
    if (relief) {
        float lod = isFeatureEnabled(FEATURE_MAINTEXARRAY) ? textureQueryLod(sMainTexArray, uv).x : textureQueryLod(sMainTex, uv).x;
        float farFade = 1.0 - smoothstep(1.0, 3.0, lod);
        // Magnified texels give stair-stepped gradients, so the detail strength also fades in from lod -2 to -0.5.
        fade = farFade * smoothstep(-2.0, -0.5, lod);
        if (uParallax > 0.0 && farFade > 0.0) {
            uvMain = parallaxUV(uv, POM_DEPTH * uParallax * farFade);
        }
    }
    vec3 normal = getNormal(uvMain);
    vec4 mainTexSample = isFeatureEnabled(FEATURE_MAINTEXARRAY)
                             ? textureGrad(sMainTexArray, vec3(uvMain, uMainTexFrame), gradX, gradY)
                             : textureGrad(sMainTex, uvMain, gradX, gradY);
#else
    vec3 normal = getNormal(uv);
    vec4 mainTexSample = isFeatureEnabled(FEATURE_MAINTEXARRAY)
                             ? texture(sMainTexArray, vec3(uv, uMainTexFrame))
                             : texture(sMainTex, uv);
#endif

    if (!isFeatureEnabled(FEATURE_ENVMAP)) {
        if (isFeatureEnabled(FEATURE_HASHEDALPHATEST)) {
            hashedAlphaTest(mainTexSample.a, fragPos.xyz);
        } else if (mainTexSample.a == 0.0) {
            discard;
        }
    }

#ifdef R_LIGHTING_MODERN
    if (relief && uMaterialDetail > 0.0) {
        // The height comes from a blurrier mip so single-texel noise does not become relief.
        vec3 coarse = isFeatureEnabled(FEATURE_MAINTEXARRAY) ? texture(sMainTexArray, vec3(uvMain, uMainTexFrame), 2.0).rgb : texture(sMainTex, uvMain, 2.0).rgb;
        normal = detailNormal(normal, fragPosWorld.xyz, rgbToLuma(coarse), 0.04 * uMaterialDetail * fade);
    }
#endif

    vec4 diffuseColor = mainTexSample;
    if (isFeatureEnabled(FEATURE_WATER)) {
        diffuseColor *= uWaterAlpha;
    }
    // An object's illumination colour moves the lighting; at full light that
    // is the surface colour scaled by twice the illumination.
    if (uIllumination.a > 0.0) {
        diffuseColor.rgb *= 2.0 * uIllumination.rgb;
    }

    float features = packGeometryFeatures(isFeatureEnabled(FEATURE_ENVMAPCUBE),
                                          isFeatureEnabled(FEATURE_SHADOWS),
                                          isFeatureEnabled(FEATURE_FOG),
                                          isFeatureEnabled(FEATURE_LIGHTMAP),
                                          isFeatureEnabled(FEATURE_UNSCALEDLIGHTS));

    vec3 eyeNormal = transpose(mat3(uViewInv)) * normal;
    eyeNormal = 0.5 * eyeNormal + 0.5;

#ifdef R_LIGHTING_MODERN
    // G-buffer packing: roughness in the eye normal alpha, metallic in the high nibble of the lightmap alpha.
    // shortcut: envmap and bumpyshiny textures share one binding, so both take the env-mapped inference; upgrade
    // by adding a feature flag if bumpyshiny surfaces need their own look.
    vec2 material = guessMaterial(mainTexSample, isFeatureEnabled(FEATURE_ENVMAP), false);
    // The guess is for level geometry; creatures keep the classic roughness (no sheen on skin and cloth).
    if (!isFeatureEnabled(FEATURE_RELIEF)) {
        material = vec2(clamp(mainTexSample.a, 0.2, 1.0), 0.0);
    }
    if (uMaterialOverride.x >= 0.0) {
        material.x = clamp(uMaterialOverride.x, 0.04, 1.0);
    }
    if (uMaterialOverride.y >= 0.0) {
        material.y = clamp(uMaterialOverride.y, 0.0, 1.0);
    }
    features += packGeometryMetallic(material.y);
#endif

    fragVelocity = motionVector(fragClip, fragPrevClip);
    fragDiffuseColor = diffuseColor;
    fragLightmapColor = isFeatureEnabled(FEATURE_LIGHTMAP)
                            ? vec4(texture(sLightmap, fragUV2).rgb, features)
                            : vec4(vec3(1.0), features);
#ifdef R_LIGHTING_MODERN
    // Alpha packing: the env map layer (below 16) in the low 6 bits, emissive override flag in bit 6, skin flag in bit 7.
    bool emissiveOverride = uMaterialOverride.z > 0.0;
    vec3 selfIllum = uSelfIllumColor.rgb;
    if (emissiveOverride) {
        selfIllum = max(selfIllum, linearToGamma(vec3(uMaterialOverride.z)));
    }
    int selfIllumFlags = (emissiveOverride ? 64 : 0) + (isFeatureEnabled(FEATURE_SKINTONE) ? 128 : 0);
    fragSelfIllumColor = vec4(selfIllum, float(uEnvMapDerivedLayer + selfIllumFlags) / 255.0);
#else
    fragSelfIllumColor = vec4(uSelfIllumColor.rgb, uEnvMapDerivedLayer / 255.0);
#endif
#ifdef R_LIGHTING_MODERN
    fragEyeNormal = vec4(eyeNormal, material.x);
#else
    fragEyeNormal = vec4(eyeNormal, 0.0);
#endif
}
