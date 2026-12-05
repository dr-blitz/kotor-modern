uniform sampler2D sGBufDepth;
uniform sampler2D sGBufEyeNormal;
uniform sampler2D sGIHistory;
uniform float uHasLitHistory;

layout(location = 0) out float fragDepth;
layout(location = 1) out vec4 fragEyeNormal;
layout(location = 2) out vec4 fragLitHistory;

// Fills the images shared with the RT pass: the opaque depth, encoded eye-space normal, and optional previous-frame lit history.
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    fragDepth = texelFetch(sGBufDepth, pixel, 0).r;
    fragEyeNormal = texelFetch(sGBufEyeNormal, pixel, 0);
    fragLitHistory = uHasLitHistory > 0.5 ? texelFetch(sGIHistory, pixel, 0) : vec4(0.0);
}
