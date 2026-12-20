#include "u_globals.glsl"
#include "u_locals.glsl"

#include "i_forcesight.glsl"
#ifdef R_LIGHTING_MODERN
#include "i_gamma.glsl"
#endif
#include "i_luma.glsl"
#include "i_math.glsl"
#include "i_lighting.glsl"
#include "i_normalmap.glsl"
#include "i_oit.glsl"

#include "i_envmap.glsl"

#ifdef R_LIGHTING_MODERN
uniform float uSaberLight;
#endif

uniform sampler2D sMainTex;
uniform sampler2DArray sMainTexArray;
uniform sampler2D sLightmap;
uniform sampler2D sEnvMap;
uniform sampler2D sNormalMap;
uniform sampler2DArray sBumpMapArray;
uniform samplerCube sEnvMapCube;

in vec4 fragPosWorld;
in vec3 fragNormalWorld;
in vec2 fragUV1;
in vec2 fragUV2;
in mat3 fragTBN;
#ifdef R_LIGHTING_MODERN
in float fragSaberTrail;
#endif

layout(location = 0) out vec4 fragColor1;
layout(location = 1) out vec4 fragColor2;

vec3 getNormal(vec2 uv) {
    if (isFeatureEnabled(FEATURE_NORMALMAP)) {
        return normalFromNormalMap(sNormalMap, uv, fragTBN);
    } else if (isFeatureEnabled(FEATURE_BUMPMAP)) {
        return normalFromBumpMap(sBumpMapArray, uv, fragTBN);
    } else {
        return normalize(fragNormalWorld);
    }
}

void main() {
    vec2 uv = vec2(uUV * vec3(fragUV1, 1.0));

    vec4 mainTexSample = isFeatureEnabled(FEATURE_MAINTEXARRAY)
                             ? texture(sMainTexArray, vec3(uv, uMainTexFrame))
                             : texture(sMainTex, uv);
    vec3 diffuseColor = mainTexSample.rgb;
    float diffuseAlpha = mainTexSample.a;

    vec3 normal = getNormal(uv);

    float objectAlpha = uColor.a;
    if (!isFeatureEnabled(FEATURE_ENVMAP)) {
        objectAlpha *= diffuseAlpha;
    }
    if (objectAlpha == 0.0) {
        discard;
    }

#ifdef R_LIGHTING_MODERN
    bool modernHdr = isFeatureEnabled(FEATURE_MODERN_HDR);
    vec3 modelColor = modernHdr ? gammaToLinear(max(uColor.rgb, vec3(0.0))) : uColor.rgb;
    vec3 ambientColor = modernHdr ? gammaToLinear(max(uAmbientColor.rgb, vec3(0.0))) : uAmbientColor.rgb;
    vec3 diffuseMatColor = modernHdr ? gammaToLinear(max(uDiffuseColor.rgb, vec3(0.0))) : uDiffuseColor.rgb;
    vec3 selfIllum = modernHdr ? gammaToLinear(max(uSelfIllumColor.rgb, vec3(0.0))) : uSelfIllumColor.rgb;
    vec3 worldAmbient = modernHdr ? gammaToLinear(max(uWorldAmbientColor.rgb, vec3(0.0))) : uWorldAmbientColor.rgb;
    if (modernHdr) {
        diffuseColor = gammaToLinear(max(diffuseColor, vec3(0.0)));
    }
#else
    vec3 modelColor = uColor.rgb;
    vec3 ambientColor = uAmbientColor.rgb;
    vec3 diffuseMatColor = uDiffuseColor.rgb;
    vec3 selfIllum = uSelfIllumColor.rgb;
    vec3 worldAmbient = uWorldAmbientColor.rgb;
#endif

    vec3 ambient = vec3(0.0);
    vec3 diffuse = selfIllum;
    if (isFeatureEnabled(FEATURE_LIGHTMAP)) {
        vec4 lightmapSample = texture(sLightmap, fragUV2);
        vec3 lmColor = lightmapSample.rgb;
#ifdef R_LIGHTING_MODERN
        if (modernHdr) {
            lmColor = gammaToLinear(max(lmColor, vec3(0.0)));
        }
#endif
        diffuse += lmColor;
        if (isFeatureEnabled(FEATURE_WATER)) {
            diffuse = mix(vec3(1.0), diffuse, 0.2);
        }
    } else if (!isFeatureEnabled(FEATURE_STATIC)) {
        ambient += ambientColor * worldAmbient;
    }
    for (int i = 0; i < uNumLights; ++i) {
        if (isFeatureEnabled(FEATURE_STATIC) && uLights[i].dynamicType != LIGHT_DYNAMIC_TYPE_ALL) {
            continue;
        }
        vec3 lightPos = uLights[i].position.xyz - fragPosWorld.xyz;
        float lightDist = length(lightPos);
#ifdef R_LIGHTING_MODERN
        float maxDist = modernHdr ? uLights[i].radius : uLights[i].radius * uLights[i].radius;
        if (lightDist > maxDist) {
            continue;
        }
        float attenuation = modernHdr ? lightAttenuationModern(uLights[i], lightDist)
                                      : lightAttenuationQuadratic(uLights[i], lightDist);
        vec3 lightColor = modernHdr ? gammaToLinear(max(uLights[i].color.rgb, vec3(0.0))) : uLights[i].color.rgb;
#else
        if (lightDist > uLights[i].radius * uLights[i].radius) {
            continue;
        }
        float attenuation = lightAttenuationQuadratic(uLights[i], lightDist);
        vec3 lightColor = uLights[i].color.rgb;
#endif
        lightColor *= lightScale(uLights[i], isFeatureEnabled(FEATURE_UNSCALEDLIGHTS));
        vec3 lightDir = lightPos / max(1e-4, lightDist);
        float diff = max(0.0, dot(normal, lightDir));
        if (uLights[i].ambientOnly) {
            ambient += attenuation * ambientColor * lightColor;
        } else {
            diffuse += diff * attenuation * diffuseMatColor * lightColor;
        }
    }
    vec3 lighting = min(vec3(1.0), ambient + max(vec3(0.0), diffuse));
    if (uIllumination.a > 0.0) {
        lighting = max(vec3(0.0), lighting + 2.0 * uIllumination.rgb - 1.0);
    }

    vec3 objectColor = lighting * modelColor * diffuseColor;
    if (uForceSight != 0 && isFeatureEnabled(FEATURE_FORCEGLOW)) {
        // The glow is added over the scene: its own colour weighted by the
        // texture's coverage.
        objectAlpha = diffuseAlpha * FORCE_SIGHT_GLOW_ALPHA;
        if (objectAlpha == 0.0) {
            discard;
        }
        objectColor = forceSightGlow(mainTexSample.rgb, uForceSightColor) / objectAlpha;
        float glowWeight = OIT_weight(gl_FragCoord.z, objectAlpha);
        fragColor1 = vec4(objectColor * glowWeight, objectAlpha);
        fragColor2 = vec4(glowWeight);
        return;
    }
    if (uForceSight != 0) {
#ifdef R_LIGHTING_MODERN
        if (modernHdr) {
            objectColor = linearToGamma(clamp(objectColor, 0.0, 1.0));
        }
#endif
        objectColor = forceSightGrey(objectColor);
        objectAlpha *= uForceSightColor.a;
    } else {
        if (isFeatureEnabled(FEATURE_ENVMAP)) {
            vec3 I = normalize(fragPosWorld.xyz - uCameraPosition.xyz);
            vec3 R = reflect(I, normal);
            vec4 envmapSample = sampleEnvMap(sEnvMap, sEnvMapCube, R);
            vec3 envColor = envmapSample.rgb;
#ifdef R_LIGHTING_MODERN
            if (modernHdr) {
                envColor = gammaToLinear(max(envColor, vec3(0.0)));
            }
#endif
            objectColor += envColor * (1.0 - diffuseAlpha);
        }
        if (isFeatureEnabled(FEATURE_WATER)) {
            objectColor *= uWaterAlpha;
        }
#ifdef R_LIGHTING_MODERN
        if (modernHdr && isFeatureEnabled(FEATURE_SABER)) {
            float trailFade = 1.0 - smoothstep(0.15, 1.0, fragSaberTrail);
            float saberGlow = 1.4 + 1.4 * clamp(uSaberLight, 0.0, 2.0);
            vec3 coreColor = max(selfIllum, vec3(0.85)) * modelColor * diffuseColor;
            objectColor = coreColor * saberGlow * mix(0.25, 1.0, trailFade);
            objectAlpha *= trailFade;
            if (objectAlpha <= 0.0) {
                discard;
            }
        }
#endif
    }

    if (isFeatureEnabled(FEATURE_PREMULALPHA)) {
        // Convert the lit SRC_ALPHA contribution, not unlit texture RGB.
        // Zero-light additive surfaces must contribute neither color nor opacity.
        objectColor *= objectAlpha;
        objectAlpha = clamp(rgbToLuma(objectColor), 0.0, 1.0);
        if (objectAlpha == 0.0) {
            discard;
        }
        objectColor /= objectAlpha;
    }
#ifdef R_LIGHTING_MODERN
    if (modernHdr && uForceSight == 0) {
        // Encode for f_oit_blend's gammaToLinear while preserving HDR headroom in RGBA16F.
        objectColor = linearToGamma(max(objectColor, vec3(0.0)));
    }
#endif

    float w = OIT_weight(gl_FragCoord.z, objectAlpha);
    fragColor1 = vec4(objectColor * w, objectAlpha);
    fragColor2 = vec4(w);
}
