uniform sampler2D sMainTex;
uniform sampler2D sVelocity;
uniform sampler2D sTaaHistory;

uniform float uHistoryValid;

noperspective in vec2 fragUV1;

out vec4 fragColor;

const float kVarianceGamma = 1.15;
const float kBaseFeedback = 0.90;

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
    vec3 currRgb = max(curr.rgb, vec3(0.0));
    if (any(isnan(currRgb)) || any(isinf(currRgb))) {
        currRgb = vec3(0.0);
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

    vec3 m1 = vec3(0.0);
    vec3 m2 = vec3(0.0);
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            ivec2 p = clamp(pixel + ivec2(dx, dy), ivec2(0), texSize - ivec2(1));
            vec3 s = max(texelFetch(sMainTex, p, 0).rgb, vec3(0.0));
            if (any(isnan(s)) || any(isinf(s))) {
                s = currRgb;
            }
            vec3 ycocg = rgbToYCoCg(s);
            m1 += ycocg;
            m2 += ycocg * ycocg;
        }
    }
    vec3 mu = m1 / 9.0;
    vec3 sigma = sqrt(max(m2 / 9.0 - mu * mu, vec3(0.0)));
    vec3 boxMin = mu - kVarianceGamma * sigma;
    vec3 boxMax = mu + kVarianceGamma * sigma;

    vec3 histYCoCg = rgbToYCoCg(histRgb);
    vec3 clampedYCoCg = clamp(histYCoCg, boxMin, boxMax);
    vec3 clampedHist = max(yCoCgToRgb(clampedYCoCg), vec3(0.0));

    float lumaCurr = max(rgbToYCoCg(currRgb).x, 0.0);
    float lumaHist = max(clampedYCoCg.x, 0.0);
    float lumaDiff = abs(lumaCurr - lumaHist) / max(max(lumaCurr, lumaHist), 0.1);
    float motionPixels = length(velocity * vec2(texSize));
    float feedback = kBaseFeedback *
                     (1.0 - 0.15 * clamp(lumaDiff, 0.0, 1.0)) *
                     (1.0 - 0.15 * clamp(motionPixels * 0.05, 0.0, 1.0));

    float wCurr = (1.0 - feedback) / (1.0 + lumaCurr);
    float wHist = feedback / (1.0 + lumaHist);
    vec3 resolved = (currRgb * wCurr + clampedHist * wHist) / max(wCurr + wHist, 1e-5);

    fragColor = vec4(max(resolved, vec3(0.0)), curr.a);
}
