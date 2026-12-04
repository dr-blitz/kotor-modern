uniform sampler2D sMainTex;
uniform sampler2D sAutoExposure;
uniform float uDeltaTime;

layout(location = 0) out float fragExposureEv;

const float MIN_EV = -0.8;
const float MAX_EV = 1.2;
const float KEY_LUM = 0.18;
const float ADAPT_SPEED = 2.0;

// Mirrors computeClampedAutoExposureEv in graphics/tonemap.h.
void main() {
    float avgLogLum = textureLod(sMainTex, vec2(0.5), 6.0).r;
    float avgLum = exp2(avgLogLum);
    float targetEv = clamp(log2(KEY_LUM / max(avgLum, 1e-4)), MIN_EV, MAX_EV);
    if (isnan(targetEv) || isinf(targetEv)) {
        targetEv = 0.0;
    }

    if (uDeltaTime <= 0.0) {
        fragExposureEv = targetEv;
        return;
    }

    float prevEv = textureLod(sAutoExposure, vec2(0.5), 0.0).r;
    if (isnan(prevEv) || isinf(prevEv)) {
        prevEv = targetEv;
    }
    float alpha = 1.0 - exp(-uDeltaTime * ADAPT_SPEED);
    fragExposureEv = clamp(prevEv + (targetEv - prevEv) * alpha, MIN_EV, MAX_EV);
}
