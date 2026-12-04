#include "u_globals.glsl"
#include "u_locals.glsl"
#include "u_particles.glsl"

#include "i_forcesight.glsl"
#ifdef R_LIGHTING_MODERN
#include "i_gamma.glsl"
#include "i_lighting.glsl"
#endif
#include "i_luma.glsl"
#include "i_oit.glsl"

uniform sampler2D sMainTex;
#ifdef R_LIGHTING_MODERN
uniform sampler2D sGBufDepth;

const float kSoftParticleFadeMeters = 0.5;

in vec4 fragPosWorld;
#endif

in vec2 fragUV1;
flat in int fragInstanceID;

layout(location = 0) out vec4 fragColor1;
layout(location = 1) out vec4 fragColor2;

#ifdef R_LIGHTING_MODERN
float linearizeParticleDepth(float depth) {
    return (uClipNear * uClipFar) / ((uClipNear - uClipFar) * depth + uClipFar);
}

// Mirrors particleutil::computeSoftParticleFade in scene/particleutil.h.
float computeSoftParticleFade(float particleDepth, float sceneDepth) {
    if (sceneDepth >= 0.99999) {
        return 1.0;
    }
    float particleZ = linearizeParticleDepth(particleDepth);
    float sceneZ = linearizeParticleDepth(sceneDepth);
    if (sceneZ < particleZ) {
        return 0.0;
    }
    return smoothstep(0.0, kSoftParticleFadeMeters, sceneZ - particleZ);
}
#endif

void main() {
    float oneOverGridX = 1.0 / uGridSize.x;
    float oneOverGridY = 1.0 / uGridSize.y;

    vec2 uv = fragUV1;
    uv.x *= oneOverGridX;
    uv.y *= oneOverGridY;

    int frame = int(uParticles[fragInstanceID].positionFrame.w);
    if (frame > 0) {
        uv.y += oneOverGridY * (frame / uGridSize.x);
        uv.x += oneOverGridX * (frame % uGridSize.x);
    }

    vec4 mainTexSample = texture(sMainTex, uv);
    vec3 mainTexColor = mainTexSample.rgb;
    float mainTexAlpha = mainTexSample.a;
    if (isFeatureEnabled(FEATURE_PREMULALPHA)) {
        mainTexAlpha = rgbToLuma(mainTexSample.rgb);
        mainTexColor *= 1.0 / max(0.0001, mainTexAlpha);
    }
#ifdef R_LIGHTING_MODERN
    vec3 objectColor = uParticles[fragInstanceID].color.rgb * mainTexColor;
    float objectAlpha = uParticles[fragInstanceID].color.a * mainTexAlpha;
    if (isFeatureEnabled(FEATURE_MODERN_HDR)) {
        ivec2 depthSize = textureSize(sGBufDepth, 0);
        ivec2 depthCoord = clamp(ivec2(gl_FragCoord.xy), ivec2(0), depthSize - ivec2(1));
        float sceneDepth = texelFetch(sGBufDepth, depthCoord, 0).r;
        objectAlpha *= computeSoftParticleFade(gl_FragCoord.z, sceneDepth);
        if (objectAlpha <= 0.0) {
            discard;
        }
        if (uForceSight != 0) {
            objectColor = forceSightGrey(objectColor);
        } else {
            vec3 texLinear;
            if (isFeatureEnabled(FEATURE_PREMULALPHA)) {
                texLinear = gammaToLinear(max(mainTexSample.rgb, vec3(0.0))) / max(0.0001, mainTexAlpha);
            } else {
                texLinear = gammaToLinear(max(mainTexColor, vec3(0.0)));
            }
            vec3 vertLinear = gammaToLinear(max(uParticles[fragInstanceID].color.rgb, vec3(0.0)));
            vec3 hdrColor = vertLinear * texLinear;
            if (isFeatureEnabled(FEATURE_PREMULALPHA)) {
                float peak = max(hdrColor.r, max(hdrColor.g, hdrColor.b));
                float intensity = mainTexAlpha * max(peak, 0.2);
                float hdrScale = mix(1.2, 2.4, smoothstep(0.1, 0.85, intensity));
                hdrColor *= hdrScale;
            } else {
                vec3 lighting = max(gammaToLinear(uWorldAmbientColor.rgb), vec3(0.22));
                for (int i = 0; i < uNumLights; ++i) {
                    if (uLights[i].ambientOnly) {
                        continue;
                    }
                    vec3 lightPos = uLights[i].position.xyz - fragPosWorld.xyz;
                    float lightDist = length(lightPos);
                    if (lightDist > uLights[i].radius) {
                        continue;
                    }
                    float attenuation = lightAttenuationModern(uLights[i], lightDist);
                    float dynamicWeight = (uLights[i].dynamicType != 0) ? 1.0 : 0.45;
                    lighting += uLights[i].multiplier * attenuation * dynamicWeight * gammaToLinear(max(uLights[i].color.rgb, vec3(0.0)));
                }
                lighting = min(lighting, vec3(2.2));
                hdrColor *= lighting;
            }
            // Encode for f_oit_blend's gammaToLinear while keeping HDR headroom in RGBA16F.
            objectColor = linearToGamma(max(hdrColor, vec3(0.0)));
        }
    } else {
        if (uForceSight != 0) {
            objectColor = forceSightGrey(objectColor);
        }
        if (objectAlpha == 0.0) {
            discard;
        }
    }
#else
    vec3 objectColor = uParticles[fragInstanceID].color.rgb * mainTexColor;
    if (uForceSight != 0) {
        objectColor = forceSightGrey(objectColor);
    }
    float objectAlpha = uParticles[fragInstanceID].color.a * mainTexAlpha;
    if (objectAlpha == 0.0) {
        discard;
    }
#endif

    float w = OIT_weight(gl_FragCoord.z, objectAlpha);
    fragColor1 = vec4(objectColor * w, objectAlpha);
    fragColor2 = vec4(w);
}
