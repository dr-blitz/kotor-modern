uniform sampler2D sMainTex;
uniform sampler2D sGBufDepth;
uniform sampler2D sVelocity;

layout(location = 0) out vec4 fragColor;
layout(location = 1) out float fragDepth;
layout(location = 2) out vec2 fragMotion;

// Fills the images shared with the upscaler: the scene colour, the opaque depth, and the motion
// vector in its convention (pixels, previous minus current, +y down).
// Mirrors streamlineMotionVector in graphics/jitter.h.
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    fragColor = texelFetch(sMainTex, pixel, 0);
    fragDepth = texelFetch(sGBufDepth, pixel, 0).r;
    fragMotion = vec2(-1.0, 1.0) * texelFetch(sVelocity, pixel, 0).rg * vec2(textureSize(sMainTex, 0));
}
