uniform sampler2D sMainTex;
uniform sampler2D sVelocity;
uniform sampler2D sTaaHistory;

uniform float uHistoryValid;

noperspective in vec2 fragUV1;

out vec4 fragColor;

vec3 rgbToYCoCg(vec3 rgb) {
    float y = 0.25 * rgb.r + 0.50 * rgb.g + 0.25 * rgb.b;
    float co = 0.50 * rgb.r - 0.50 * rgb.b;
    float cg = -0.25 * rgb.r + 0.50 * rgb.g - 0.25 * rgb.b;
    return vec3(y, co, cg);
}

vec3 yCoCgToRgb(vec3 ycocg) {
    float tmp = ycocg.x - ycocg.z;
    return vec3(tmp + ycocg.y, ycocg.x + ycocg.z, tmp - ycocg.y);
}

// HDR temporal anti-aliasing with 3x3 YCoCg variance clipping and velocity reprojection.
// Mirrors rgbToYCoCg / yCoCgToRgb / varianceClipYCoCg in graphics/taa.h.
void main() {
    ivec2 texSize = textureSize(sMainTex, 0);
    ivec2 pixel = clamp(ivec2(gl_FragCoord.xy), ivec2(0), texSize - ivec2(1));
    vec4 curr = texelFetch(sMainTex, pixel, 0);
    vec3 currRgb = curr.rgb;
    if (any(isnan(currRgb)) || any(isinf(currRgb))) {
        currRgb = vec3(0.0);
    } else {
        currRgb = max(currRgb, vec3(0.0));
    }

    vec2 uv = (vec2(pixel) + 0.5) / vec2(texSize);
    vec2 velocity = texelFetch(sVelocity, pixel, 0).rg;
    vec2 prevUV = uv - velocity;

    if (uHistoryValid <= 0.5 ||
        any(isnan(prevUV)) ||
        any(lessThan(prevUV, vec2(0.0))) ||
        any(greaterThan(prevUV, vec2(1.0)))) {
        fragColor = vec4(currRgb, curr.a);
        return;
    }

    vec3 histSample = textureLod(sTaaHistory, prevUV, 0.0).rgb;
    if (any(isnan(histSample)) || any(isinf(histSample))) {
        fragColor = vec4(currRgb, curr.a);
        return;
    }
    vec3 histRgb = max(histSample, vec3(0.0));

    float motionPixels = length(velocity * vec2(texSize));
    float motionFactor = clamp(motionPixels * 0.5, 0.0, 1.0);
    float varianceGamma = mix(2.0, 1.0, motionFactor);

    vec3 m1 = vec3(0.0);
    vec3 m2 = vec3(0.0);
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            ivec2 p = clamp(pixel + ivec2(dx, dy), ivec2(0), texSize - ivec2(1));
            vec3 s = texelFetch(sMainTex, p, 0).rgb;
            if (any(isnan(s)) || any(isinf(s))) {
                s = currRgb;
            } else {
                s = max(s, vec3(0.0));
            }
            vec3 ycocg = rgbToYCoCg(s);
            m1 += ycocg;
            m2 += ycocg * ycocg;
        }
    }
    vec3 mu = m1 / 9.0;
    vec3 sigma = sqrt(max(m2 / 9.0 - mu * mu, vec3(0.0)));
    vec3 boxMin = mu - varianceGamma * sigma;
    vec3 boxMax = mu + varianceGamma * sigma;

    vec3 histYCoCg = rgbToYCoCg(histRgb);
    vec3 clampedYCoCg = clamp(histYCoCg, boxMin, boxMax);
    vec3 clampedHist = max(yCoCgToRgb(clampedYCoCg), vec3(0.0));

    float lumaCurr = max(rgbToYCoCg(currRgb).x, 0.0);
    float lumaHist = max(rgbToYCoCg(clampedHist).x, 0.0);
    float feedback = mix(0.96, 0.85, motionFactor);

    vec3 currTm = currRgb / (1.0 + lumaCurr);
    vec3 histTm = clampedHist / (1.0 + lumaHist);
    vec3 resolvedTm = mix(currTm, histTm, feedback);
    float resolvedTmLuma = clamp(rgbToYCoCg(resolvedTm).x, 0.0, 0.9999);
    vec3 resolved = resolvedTm / max(1.0 - resolvedTmLuma, 1e-4);

    fragColor = vec4(max(resolved, vec3(0.0)), curr.a);
}
