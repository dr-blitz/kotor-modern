#include "u_screeneffect.glsl"

#include "i_coords.glsl"
#include "i_ssgi.glsl"

uniform sampler2D sGI;
uniform sampler2D sGBufDepth;
uniform sampler2D sGBufEyeNormal;

out vec4 fragColor;

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 hs = textureSize(sGI, 0);
    ivec2 fp = p * 2;
    if (texelFetch(sGBufDepth, fp, 0).r >= 1.0) {
        fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    float z0 = reconstructViewPosFetch(fp, sGBufDepth).z;
    vec3 n0 = normalize(2.0 * texelFetch(sGBufEyeNormal, fp, 0).xyz - 1.0);
    vec3 sum = vec3(0.0);
    float wsum = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            ivec2 q = clamp(p + ivec2(x, y), ivec2(0), hs - 1);
            ivec2 fq = q * 2;
            if (texelFetch(sGBufDepth, fq, 0).r >= 1.0) {
                continue;
            }
            float zq = reconstructViewPosFetch(fq, sGBufDepth).z;
            vec3 nq = normalize(2.0 * texelFetch(sGBufEyeNormal, fq, 0).xyz - 1.0);
            float w = giEdgeWeight(z0, n0, zq, nq);
            sum += texelFetch(sGI, q, 0).rgb * w;
            wsum += w;
        }
    }
    fragColor = vec4(wsum > 0.0 ? sum / wsum : vec3(0.0), 1.0);
}
