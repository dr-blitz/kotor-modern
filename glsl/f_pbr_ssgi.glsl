#include "u_screeneffect.glsl"

#include "i_coords.glsl"

const int NUM_DIRS = 8;
const int NUM_STEPS = 12;
const float RAY_LENGTH = 4.0;
const float MAX_RADIANCE = 8.0;

uniform sampler2D sGBufDepth;
uniform sampler2D sGBufEyeNormal;
uniform sampler2D sVelocity;
uniform sampler2D sGIHistory;

// 0 until the previous frame's result is a usable radiance source.
uniform float uGIHistoryValid;

out vec4 fragColor;

float interleavedGradientNoise(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

// Radiance seen from view-space origin along dir: the previous frame's lit colour of the first surface
// the ray passes behind, reprojected with the camera-only velocity. Mirrors reprojectGIHistory in graphics/ssgi.h.
vec3 traceBounce(vec3 origin, vec3 dir, float jitter) {
    vec2 size = vec2(textureSize(sGBufDepth, 0));
    for (int s = 0; s < NUM_STEPS; ++s) {
        float x = (float(s) + jitter) / float(NUM_STEPS);
        float t = RAY_LENGTH * x * x;
        vec3 p = origin + dir * t;
        vec4 c = uProjection * vec4(p, 1.0);
        if (c.w <= 0.0) {
            break;
        }
        vec2 uv = c.xy / c.w * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0)))) {
            break;
        }
        ivec2 px = ivec2(uv * size);
        if (texelFetch(sGBufDepth, px, 0).r >= 1.0) {
            continue;
        }
        float diff = reconstructViewPosFetch(px, sGBufDepth).z - p.z;
        if (diff < 0.02 || diff > 0.4 + 0.25 * t) {
            continue;
        }
        // The ray has gone behind a surface; it only lends light if it faces the shaded point.
        vec3 nq = normalize(2.0 * texelFetch(sGBufEyeNormal, px, 0).xyz - 1.0);
        if (dot(nq, -dir) <= 0.0) {
            return vec3(0.0);
        }
        vec2 prevUV = (vec2(px) + 0.5) / size - texelFetch(sVelocity, px, 0).xy;
        if (any(lessThan(prevUV, vec2(0.002))) || any(greaterThan(prevUV, vec2(0.998)))) {
            return vec3(0.0);
        }
        vec3 radiance = min(texture(sGIHistory, prevUV).rgb, vec3(MAX_RADIANCE));
        return radiance * (1.0 - x);
    }
    return vec3(0.0);
}

void main() {
    // Half-resolution texel p stands for the full-resolution texel 2p.
    ivec2 fp = ivec2(gl_FragCoord.xy) * 2;
    vec3 gi = vec3(0.0);
    if (uGIHistoryValid > 0.0 && texelFetch(sGBufDepth, fp, 0).r < 1.0) {
        vec3 P = reconstructViewPosFetch(fp, sGBufDepth);
        vec3 N = normalize(2.0 * texelFetch(sGBufEyeNormal, fp, 0).xyz - 1.0);
        vec3 up = abs(N.z) < 0.99 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
        vec3 T = normalize(cross(up, N));
        vec3 B = cross(N, T);
        float n0 = interleavedGradientNoise(gl_FragCoord.xy);
        float n1 = interleavedGradientNoise(gl_FragCoord.xy + vec2(5.588238));
        vec3 origin = P + N * (0.02 + 0.005 * abs(P.z));
        for (int i = 0; i < NUM_DIRS; ++i) {
            // Cosine-weighted hemisphere: the average of the hits is the irradiance over pi.
            float u = fract((float(i) + 0.5) / float(NUM_DIRS) + n0);
            float phi = 6.2831853 * fract(float(i) * 0.618034 + n1);
            float sinT = sqrt(u);
            vec3 dir = T * (cos(phi) * sinT) + B * (sin(phi) * sinT) + N * sqrt(1.0 - u);
            gi += traceBounce(origin, dir, 0.05 + 0.95 * n0);
        }
        gi /= float(NUM_DIRS);
    }
    if (any(isnan(gi)) || any(isinf(gi))) {
        gi = vec3(0.0);
    }
    fragColor = vec4(gi, 1.0);
}
