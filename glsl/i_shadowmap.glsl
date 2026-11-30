const int NUM_SHADOW_CASCADES = 4;
const int NUM_PCF_SAMPLES = 20;

const float PCF_SAMPLE_RADIUS = 0.1;

const vec3 PCF_SAMPLE_OFFSETS[20] = vec3[](
    vec3(1, 1, 1), vec3(1, -1, 1), vec3(-1, -1, 1), vec3(-1, 1, 1),
    vec3(1, 1, -1), vec3(1, -1, -1), vec3(-1, -1, -1), vec3(-1, 1, -1),
    vec3(1, 1, 0), vec3(1, -1, 0), vec3(-1, -1, 0), vec3(-1, 1, 0),
    vec3(1, 0, 1), vec3(-1, 0, 1), vec3(1, 0, -1), vec3(-1, 0, -1),
    vec3(0, 1, 1), vec3(0, -1, 1), vec3(0, -1, -1), vec3(0, 1, -1));

#ifdef R_LIGHTING_MODERN
// Percentage-closer soft shadows. The penumbra comes from the same formulas as graphics/shadow.h.
const int PCSS_BLOCKER_TAPS = 16;
const int PCSS_FILTER_TAPS = 32;
const float PCSS_CASCADE_BLEND = 0.1;
const float PCSS_DIR_LIGHT_DISTANCE = 25.0;
const float PCSS_DIR_LIGHT_SIZE = 1.25;
const float PCSS_DIR_MAX_RADIUS = 0.4;
const float PCSS_POINT_LIGHT_SIZE = 0.5;
const float PCSS_POINT_MAX_RADIUS = 0.75;
const float PCSS_GOLDEN_ANGLE = 2.399963;

float penumbraWidth(float receiverDepth, float blockerDepth, float lightSize) {
    return lightSize * max(0.0, receiverDepth - blockerDepth) / max(blockerDepth, 1e-4);
}

float cascadeBlendWeight(float viewDepth, float prevFar, float farPlane, float blendFraction) {
    float start = farPlane - blendFraction * (farPlane - prevFar);
    float t = clamp((viewDepth - start) / max(farPlane - start, 1e-4), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// A fixed disk, the same for every pixel: rotating it per pixel reads as hatching.
vec2 vogelDisk(int i, int n) {
    float r = sqrt((float(i) + 0.5) / float(n));
    float a = float(i) * PCSS_GOLDEN_ANGLE;
    return r * vec2(cos(a), sin(a));
}

float getCascadeShadowPCSS(int cascade, vec3 worldPos, vec3 normal, sampler2DArray tex) {
    mat4 M = uShadowLightSpace[cascade];
    vec3 toLight = normalize(vec3(M[0][2], M[1][2], M[2][2]));
    // Orthographic: NDC per world unit is the length of each matrix row.
    float uvPerWorld = 0.5 * length(vec3(M[0][0], M[1][0], M[2][0]));
    float depthPerWorld = 0.5 * length(vec3(M[0][2], M[1][2], M[2][2]));
    float texelWorld = 1.0 / (uvPerWorld * float(textureSize(tex, 0).x));

    float NdotL = clamp(dot(normal, toLight), 0.0, 1.0);
    float sinT = sqrt(1.0 - NdotL * NdotL);
    float tanT = min(sinT / max(NdotL, 0.05), 3.0);

    vec3 offsetPos = worldPos + normal * texelWorld * 1.5 * sinT;
    vec4 lightSpacePos = M * vec4(offsetPos, 1.0);
    vec3 proj = 0.5 * (lightSpacePos.xyz / lightSpacePos.w) + 0.5;
    if (proj.z > 1.0)
        return 0.0;

    float softness = uShadowSoftness;
    float maxRadius = PCSS_DIR_MAX_RADIUS * softness;
    float minRadius = 1.5 * texelWorld;
    float bias = texelWorld * (0.5 + tanT) * depthPerWorld;
    float receiver = proj.z - bias;

    // Blocker search
    float blockerSum = 0.0;
    float numBlockers = 0.0;
    for (int i = 0; i < PCSS_BLOCKER_TAPS; ++i) {
        vec2 uv = proj.xy + vogelDisk(i, PCSS_BLOCKER_TAPS) * maxRadius * uvPerWorld;
        float d = texture(tex, vec3(uv, cascade)).r;
        if (d < receiver) {
            blockerSum += d;
            numBlockers += 1.0;
        }
    }
    if (numBlockers == 0.0)
        return 0.0;

    float gap = (receiver - blockerSum / numBlockers) / depthPerWorld;
    float width = penumbraWidth(PCSS_DIR_LIGHT_DISTANCE + gap, PCSS_DIR_LIGHT_DISTANCE, PCSS_DIR_LIGHT_SIZE * softness);
    float radius = clamp(0.5 * width, minRadius, max(maxRadius, minRadius));
    // Taps far from the centre sit on a tilted surface at a different depth.
    float tapBias = radius * min(tanT, 2.0) * depthPerWorld * 0.5;

    float shadow = 0.0;
    for (int i = 0; i < PCSS_FILTER_TAPS; ++i) {
        vec2 disk = vogelDisk(i, PCSS_FILTER_TAPS);
        float d = texture(tex, vec3(proj.xy + disk * radius * uvPerWorld, cascade)).r;
        shadow += (receiver - tapBias * length(disk) > d) ? 1.0 : 0.0;
    }
    return shadow / float(PCSS_FILTER_TAPS);
}

float getDirectionalLightShadowPCSS(vec3 viewPos, vec3 worldPos, vec3 normal, sampler2DArray tex) {
    float viewDepth = abs(viewPos.z);
    int cascade = NUM_SHADOW_CASCADES - 1;
    for (int i = 0; i < NUM_SHADOW_CASCADES; ++i) {
        if (viewDepth < uShadowCascadeFarPlanes[i]) {
            cascade = i;
            break;
        }
    }
    float shadow = getCascadeShadowPCSS(cascade, worldPos, normal, tex);
    if (cascade < NUM_SHADOW_CASCADES - 1) {
        float prevFar = cascade > 0 ? uShadowCascadeFarPlanes[cascade - 1] : 0.0;
        float w = cascadeBlendWeight(viewDepth, prevFar, uShadowCascadeFarPlanes[cascade], PCSS_CASCADE_BLEND);
        if (w > 0.0) {
            shadow = mix(shadow, getCascadeShadowPCSS(cascade + 1, worldPos, normal, tex), w);
        }
    }
    return shadow;
}

float getPointLightShadowPCSS(vec3 worldPos, vec3 normal, samplerCube tex) {
    vec3 fragToLight = worldPos - uShadowLightPosition.xyz;
    float dist = length(fragToLight);
    vec3 toLight = -fragToLight / max(dist, 1e-4);
    // The cube faces have a 90 degree field of view.
    float texelWorld = 2.0 * dist / float(textureSize(tex, 0).x);

    float NdotL = clamp(dot(normal, toLight), 0.0, 1.0);
    float sinT = sqrt(1.0 - NdotL * NdotL);
    float tanT = min(sinT / max(NdotL, 0.05), 3.0);

    fragToLight += normal * texelWorld * 1.5 * sinT;
    float receiver = length(fragToLight) - texelWorld * (0.5 + tanT);

    vec3 axis = normalize(fragToLight);
    vec3 t = normalize(cross(axis, abs(axis.z) < 0.99 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0)));
    vec3 b = cross(axis, t);

    float softness = uShadowSoftness;
    float lightSize = PCSS_POINT_LIGHT_SIZE * softness;
    float maxRadius = PCSS_POINT_MAX_RADIUS * softness;
    float minRadius = 1.5 * texelWorld;

    float blockerSum = 0.0;
    float numBlockers = 0.0;
    for (int i = 0; i < PCSS_BLOCKER_TAPS; ++i) {
        vec2 p = vogelDisk(i, PCSS_BLOCKER_TAPS) * lightSize;
        float d = 2500.0 * texture(tex, fragToLight + t * p.x + b * p.y).r;
        if (d < receiver) {
            blockerSum += d;
            numBlockers += 1.0;
        }
    }
    float shadow = 0.0;
    if (numBlockers > 0.0) {
        float width = penumbraWidth(receiver, blockerSum / numBlockers, lightSize);
        float radius = clamp(0.5 * width, minRadius, max(maxRadius, minRadius));
        float tapBias = radius * min(tanT, 2.0) * 0.5;
        for (int i = 0; i < PCSS_FILTER_TAPS; ++i) {
            vec2 disk = vogelDisk(i, PCSS_FILTER_TAPS);
            vec2 p = disk * radius;
            float d = 2500.0 * texture(tex, fragToLight + t * p.x + b * p.y).r;
            shadow += (receiver - tapBias * length(disk) > d) ? 1.0 : 0.0;
        }
        shadow /= float(PCSS_FILTER_TAPS);
    }
    return shadow * (1.0 - smoothstep(uShadowRadius, 2.0 * uShadowRadius, dist));
}
#endif

float getDirectionalLightShadow(vec3 viewPos, vec3 worldPos, sampler2DArray tex) {
    int cascade = NUM_SHADOW_CASCADES - 1;
    for (int i = 0; i < NUM_SHADOW_CASCADES; ++i) {
        if (abs(viewPos.z) < uShadowCascadeFarPlanes[i]) {
            cascade = i;
            break;
        }
    }

    vec4 lightSpacePos = uShadowLightSpace[cascade] * vec4(worldPos, 1.0);
    vec3 projCoords = lightSpacePos.xyz / lightSpacePos.w;
    projCoords = 0.5 * projCoords + 0.5;

    float currentDepth = projCoords.z;
    if (currentDepth > 1.0)
        return 0.0;

    // A hard shadow takes its edge from the one sample under the fragment.
    if (uShadowSoft == 0) {
        float depth = texture(tex, vec3(projCoords.xy, cascade)).r;
        return currentDepth > depth ? 1.0 : 0.0;
    }

    float shadow = 0.0;
    vec2 texelSize = 1.0 / vec2(textureSize(tex, 0));
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(tex, vec3(projCoords.xy + vec2(x, y) * texelSize, cascade)).r;
            shadow += currentDepth > pcfDepth ? 1.0 : 0.0;
        }
    }
    shadow /= 9.0;

    return shadow;
}

float getPointLightShadow(vec3 worldPos, samplerCube tex) {
    vec3 fragToLight = worldPos - uShadowLightPosition.xyz;
    float currentDepth = length(fragToLight);

    float shadow = 0.0;
    if (uShadowSoft == 0) {
        float closestDepth = 2500.0 * texture(tex, fragToLight).r;
        shadow = currentDepth > closestDepth ? 1.0 : 0.0;
    } else {
        for (int i = 0; i < NUM_PCF_SAMPLES; ++i) {
            float closestDepth = 2500.0 * texture(tex, fragToLight + PCF_SAMPLE_RADIUS * PCF_SAMPLE_OFFSETS[i]).r;
            shadow += currentDepth > closestDepth ? 1.0 : 0.0;
        }
        shadow /= NUM_PCF_SAMPLES;
    }
    shadow *= 1.0 - smoothstep(uShadowRadius, 2.0 * uShadowRadius, currentDepth);

    return shadow;
}

float getShadow(vec3 viewPos, vec3 worldPos, vec3 normal,
                sampler2DArray tex, samplerCube cubeTex) {
#ifdef R_LIGHTING_MODERN
    // Hard shadows and a softness of 0 keep the plain filters.
    if (uShadowSoft != 0 && uShadowSoftness > 0.0) {
        float soft = (uShadowLightPosition.w == 0.0)
                         ? getDirectionalLightShadowPCSS(viewPos, worldPos, normal, tex)
                         : getPointLightShadowPCSS(worldPos, normal, cubeTex);
        return soft * uShadowStrength;
    }
#endif
    float shadow = (uShadowLightPosition.w == 0.0)
                       ? getDirectionalLightShadow(viewPos, worldPos, tex)
                       : getPointLightShadow(worldPos, cubeTex);
    shadow *= uShadowStrength;
    return shadow;
}
