#include "u_globals.glsl"
#include "u_locals.glsl"

#include "i_coords.glsl"
#include "i_fog.glsl"
#include "i_forcesight.glsl"
#include "i_gamma.glsl"
#include "i_gbuf.glsl"
#include "i_lighting.glsl"
#include "i_luma.glsl"
#include "i_math.glsl"
#include "i_shadowmap.glsl"
#include "i_ssgi.glsl"
#include "i_contactshadow.glsl"

#include "i_pbr.glsl"

uniform float uBakedLightStrength;
// Modern lighting: bounce light strength (0 = no bounce light pass this frame) and contact shadows on/off.
uniform float uSSGI;
uniform float uContactShadows;
// Modern lighting: how much of the baked sun a dynamic shadow (a character, a prop) takes from a lightmapped surface.
const float kBakedShadowDepth = 0.6;
// Wrap lighting strength on skin, 0 to 1.
uniform float uSubsurface;
#ifdef R_LIGHTING_MODERN
// Ray-traced dynamic light shadows: channel k of sRTShadows is the visibility of light uRTShadowLightIndices[k] (-1 = none).
uniform float uRTShadowsEnabled;
uniform vec4 uRTShadowLightIndices;
uniform sampler2D sRTShadows;
uniform float uRTReflectionsEnabled;
uniform sampler2D sRTReflections;
#endif

uniform sampler2D sMainTex;
uniform sampler2D sLightmap;
uniform sampler2D sGBufSelfIllum;
uniform sampler2D sGBufEyeNormal;
uniform sampler2D sGBufDepth;
uniform sampler2D sGI;
uniform sampler2D sBRDFLUT;
uniform sampler2DArray sShadowMap;
uniform samplerCube sShadowMapCube;
uniform samplerCubeArray sIrradianceMapArray;
uniform samplerCubeArray sPrefilteredEnvMapArray;
#ifdef R_SSAO
uniform sampler2D sSSAO;
#endif
#ifdef R_SSR
uniform sampler2D sSSR;
#endif

noperspective in vec2 fragUV1;

layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragHilights;

const float MAX_REFLECTION_LOD = 4.0;

void main() {
    vec2 uv = fragUV1;

    // Where no geometry is drawn, the frame keeps its clear colour.
    if (texture(sGBufDepth, uv).r >= 1.0) {
        discard;
    }

    vec4 mainTexSample = texture(sMainTex, uv);
    vec4 lightmapSample = texture(sLightmap, uv);
    vec4 selfIllumSample = texture(sGBufSelfIllum, uv);
    vec3 eyePos = reconstructViewPos(uv, sGBufDepth);
    vec4 eyeNormalSample = texture(sGBufEyeNormal, uv);
    vec3 eyeNormal = normalize(2.0 * eyeNormalSample.xyz - 1.0);
#ifdef R_SSAO
    vec4 ssaoSample = texture(sSSAO, uv);
#endif
#ifdef R_SSR
    vec4 ssrSample = texture(sSSR, uv);
#endif

    vec3 fragPosWorld = (uViewInv * vec4(eyePos, 1.0)).xyz;
    vec3 normal = (uViewInv * vec4(eyeNormal, 0.0)).xyz;
    vec3 V = normalize(uCameraPosition.xyz - fragPosWorld);
    vec3 R = reflect(-V, normal);

    vec3 albedo = gammaToLinear(mainTexSample.rgb);
    vec3 emission = gammaToLinear(selfIllumSample.rgb);
    float metallic = 0.0;
#ifdef R_LIGHTING_MODERN
    // Roughness comes from the G-buffer; 0 is written by passes that infer nothing (grass, debug meshes).
    float roughness = eyeNormalSample.a > 0.0 ? eyeNormalSample.a : 0.85;
#else
    float roughness = clamp(mainTexSample.a, 0.2, 1.0);
#endif
#ifdef R_SSAO
    float ao = ssaoSample.r;
#else
    float ao = 1.0;
#endif
    int selfIllumAlpha = int(round(selfIllumSample.a * 255.0));
#ifdef R_LIGHTING_MODERN
    // The self illumination alpha carries the env map layer in its low 6 bits, emissive override in bit 6, and skin flag in bit 7.
    bool skin = (selfIllumAlpha & 128) != 0;
    bool emissiveOverride = (selfIllumAlpha & 64) != 0;
    int envMapDerivedLayer = selfIllumAlpha & 63;
#else
    int envMapDerivedLayer = selfIllumAlpha;
#endif
    vec3 irradianceSample = texture(sIrradianceMapArray, vec4(R, envMapDerivedLayer)).rgb;
    vec3 prefilteredEnvMapSample = textureLod(sPrefilteredEnvMapArray, vec4(R, envMapDerivedLayer), roughness * MAX_REFLECTION_LOD).rgb;
#ifdef R_SSR
    vec3 environment = mix(
        gammaToLinear(prefilteredEnvMapSample),
        gammaToLinear(ssrSample.rgb),
        (1.0 - roughness) * ssrSample.a);
#else
    vec3 environment = gammaToLinear(prefilteredEnvMapSample.rgb);
#endif

    bool envmapped;
    bool shadowsEnabled;
    bool fogEnabled;
    bool lightmapped;
    bool unscaledLights;
    unpackGeometryFeatures(lightmapSample.a, envmapped, shadowsEnabled, fogEnabled, lightmapped, unscaledLights);
    environment *= int(envmapped);
#ifdef R_LIGHTING_MODERN
    if (uRTReflectionsEnabled > 0.5) {
        vec4 rtRefl = texelFetch(sRTReflections, ivec2(gl_FragCoord.xy), 0);
        if (rtRefl.a > 0.001) {
            float rtWeight = envmapped ? rtRefl.a : (rtRefl.a * (1.0 - smoothstep(0.15, 0.50, roughness)) * 0.85);
            environment = mix(environment, rtRefl.rgb, clamp(rtWeight, 0.0, 1.0));
        }
    }
    metallic = unpackGeometryMetallic(lightmapSample.a);
#endif

    float dynamicShadow = getShadow(eyePos, fragPosWorld, normal, sShadowMap, sShadowMapCube);
    float shadow = dynamicShadow;
    shadow = max(shadow, 1.0 - rgbToLuma(lightmapSample.rgb));
    shadow *= int(shadowsEnabled);

    float fog = int(fogEnabled) * getFog(fragPosWorld);

    vec3 ambientD = vec3(0.0);
    vec3 ambientS = vec3(0.0);
    vec3 directD = vec3(0.0);
    vec3 directS = vec3(0.0);

    // lighting
    {
        float NdotV = max(0.0, dot(normal, V));

        vec3 F0 = mix(vec3(0.04), albedo, metallic);

#ifdef R_LIGHTING_MODERN
        // The lightmap is baked diffuse irradiance and stands in for the world ambient where there is one.
        vec3 irradiance = lightmapped
                              ? uBakedLightStrength * gammaToLinear(lightmapSample.rgb) * (1.0 - kBakedShadowDepth * dynamicShadow * float(shadowsEnabled))
                              : gammaToLinear(uWorldAmbientColor.rgb);
#else
        vec3 irradiance = gammaToLinear(uWorldAmbientColor.rgb);
#endif
        irradiance += int(envmapped) * gammaToLinear(irradianceSample);
#ifdef R_LIGHTING_MODERN
        // One diffuse bounce, in the same irradiance-over-pi units as the ambient.
        if (uSSGI > 0.0) {
            irradiance += uSSGI * upsampleGI(sGI, sGBufDepth, sGBufEyeNormal, ivec2(gl_FragCoord.xy), eyePos.z, eyeNormal);
        }
        // shortcut: contact shadows march for the first lights that matter at this pixel, not the strongest overall;
        // upgrade by ranking lights per frame on the CPU.
        int contactBudget = 3;
        bool rtShadows = uRTShadowsEnabled > 0.5;
        vec4 rtVisibility = rtShadows ? texelFetch(sRTShadows, ivec2(gl_FragCoord.xy), 0) : vec4(1.0);
        ivec4 rtLightIndices = ivec4(uRTShadowLightIndices);
#endif

        // lights
        {
            float a = roughness * roughness;
            float a2 = a * a;

            float k = roughness + 1.0;
            k *= k;
            k *= (1.0 / 8.0);

            for (int i = 0; i < uNumLights; ++i) {
#ifdef R_LIGHTING_MODERN
                // Dynamic-only lights do not affect lightmapped room surfaces.
                if (lightmapped && uLights[i].dynamicType == LIGHT_DYNAMIC_TYPE_DYNAMIC_ONLY) {
                    continue;
                }
                // Static lights (dynamicType == 0) are already baked into the room lightmap, so suppress
                // their diffuse/ambient contribution on lightmapped surfaces while retaining specular directS.
                // Dynamic lights (LIGHT_DYNAMIC_TYPE_ALL, or any light on non-lightmapped surfaces) give full diffuse + specular.
                bool bakedStaticLight = lightmapped && (uLights[i].dynamicType == 0);
#endif
                vec3 fragToLight = uLights[i].position.xyz - fragPosWorld;
                float lightDist = length(fragToLight);
                if (lightDist > uLights[i].radius) {
                    continue;
                }
                float attenuation = lightAttenuationModern(uLights[i], lightDist);
                vec3 radiance = lightScale(uLights[i], unscaledLights) * attenuation * gammaToLinear(uLights[i].color.rgb);
#ifdef R_LIGHTING_MODERN
                // A ray-traced light is shadowed by its RT visibility and needs no contact shadow march.
                bool rtShadowed = false;
                if (rtShadows) {
                    for (int k = 0; k < 4; ++k) {
                        if (rtLightIndices[k] == i) {
                            radiance *= rtVisibility[k];
                            rtShadowed = true;
                        }
                    }
                }
#endif
                if (uLights[i].ambientOnly) {
#ifdef R_LIGHTING_MODERN
                    if (!bakedStaticLight) {
                        irradiance += radiance;
                    }
#else
                    irradiance += radiance;
#endif
                } else {
                    vec3 L = fragToLight / max(1e-4, lightDist);
                    vec3 H = normalize(V + L);

                    float NdotL = max(0.0, dot(normal, L));
                    float NdotH = max(0.0, dot(normal, H));
#ifdef R_LIGHTING_MODERN
                    if (!bakedStaticLight && !rtShadowed && uContactShadows > 0.0 && contactBudget > 0 && NdotL > 0.05 && rgbToLuma(radiance) * NdotL > 0.02) {
                        --contactBudget;
                        radiance *= 1.0 - contactShadow(eyePos + eyeNormal * 0.03, mat3(uView) * L, lightDist, sGBufDepth);
                    }
#endif
                    float VdotH = max(0.0, dot(V, H));

                    float D = PBR_distributionGGX(NdotH * NdotH, a2);
                    float G = PBR_geometrySmith(NdotL, NdotV, k);
                    vec3 F = PBR_fresnelSchlick(VdotH, F0);
                    vec3 spec = (D * G * F) / max(1e-4, 4.0 * NdotL * NdotV);

                    vec3 kD = vec3(1.0) - F;
                    kD *= 1.0 - metallic;

                    // An unscaled light gives a white surface facing it its
                    // colour, as in Retro, so its diffuse share is not
                    // divided by pi; its highlight keeps PBR's scale.
                    float diffuseScale = unscaledLights ? 1.0 : 1.0 / PI;
#ifdef R_LIGHTING_MODERN
                    if (!bakedStaticLight) {
                        // Skin: the cosine wraps past the terminator and the wrapped part is tinted warm, standing in
                        // for light scattered under the surface. Zero subsurface leaves plain NdotL.
                        // Mirrors wrapLight() in graphics/surfacedetail.h.
                        float wrap = 0.5 * uSubsurface;
                        float wrapped = skin ? clamp((dot(normal, L) + wrap) / (1.0 + wrap), 0.0, 1.0) : NdotL;
                        vec3 diffuseTerm = NdotL + (wrapped - NdotL) * vec3(1.0, 0.35, 0.2);
                        // Every surface keeps PBR's 1/pi here, unscaled or not: modern exposure and tone mapping are
                        // calibrated to it, and characters wash out without it.
                        directD += kD / PI * radiance * diffuseTerm;
                    }
#else
                    directD += kD * diffuseScale * radiance * NdotL;
#endif
                    directS += spec * radiance * NdotL;
                }
            }
        }

        vec3 F = PBR_fresnelSchlickRoughness(NdotV, F0, roughness);

        vec3 kS = F;
        vec3 kD = 1.0 - kS;
        kD *= 1.0 - metallic;

        vec4 brdfSample = texture(sBRDFLUT, vec2(NdotV, roughness));

        ambientD = kD * irradiance;
        ambientS = environment * (F * brdfSample.x + brdfSample.y);
    }

    vec3 selfillumstep = step(1e-4, selfIllumSample.rgb);
    float selfillumed = max(selfillumstep.x, max(selfillumstep.y, selfillumstep.z));

#ifdef R_LIGHTING_MODERN
    // Linear HDR radiance; the tone-mapping pass encodes it. Fog is blended in linear space too.
    vec3 diffuseLight = ao * ambientD + (1.0 - shadow) * (max(vec3(0.0), directD) + (emissiveOverride ? vec3(0.0) : emission));
    // Surfaces without a lightmap (characters, the menus' model previews) are lit by an ambient authored for the
    // classic clamp; unclamped, ambient plus key light washes them out. Baked light keeps its HDR range.
    if (!lightmapped) {
        diffuseLight = min(diffuseLight, vec3(1.0));
    }
    if (emissiveOverride) {
        diffuseLight += emission;
    }
    vec3 color = diffuseLight * albedo;
    if (uForceSight != 0) {
        color = gammaToLinear(forceSightGrey(linearToGamma(min(vec3(1.0), color))));
    } else {
        color += ao * ambientS;
        color += (1.0 - selfillumed) * (1.0 - shadow) * max(vec3(0.0), directS);
    }
    color = max(color, vec3(0.0));
    color = mix(color, gammaToLinear(uFogColor.rgb), fog);

    // Bloom source: what exceeds a luminance threshold on the HDR radiance of self-illuminated surfaces.
    vec3 hilights = selfillumed * smoothstep(0.8, 1.0, rgbToLuma(color)) * color;
#else
    vec3 color = min(vec3(1.0), ao * ambientD + (1.0 - shadow) * (max(vec3(0.0), directD) + emission)) * albedo;
    if (uForceSight != 0) {
        color = forceSightGrey(linearToGamma(color));
    } else {
        color += ao * ambientS;
        color += (1.0 - selfillumed) * (1.0 - shadow) * max(vec3(0.0), directS);
        color = linearToGamma(color);
    }
    color = mix(color, uFogColor.rgb, fog);

    vec3 hilights = selfillumed * step(0.95, color) * color;
#endif

    // Every pixel that reaches here has a surface drawn, which covers what
    // is behind it; an environment-mapped surface's texture alpha is its
    // reflection mask, not its cover.
    fragColor = vec4(color, 1.0);
    fragHilights = vec4(hilights, 0.0);
}
