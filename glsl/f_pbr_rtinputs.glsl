uniform sampler2D sGBufDepth;
uniform sampler2D sGBufEyeNormal;

layout(location = 0) out float fragDepth;
layout(location = 1) out vec4 fragEyeNormal;

// Fills the images shared with the RT shadow pass: the opaque depth and the encoded eye-space normal.
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    fragDepth = texelFetch(sGBufDepth, pixel, 0).r;
    fragEyeNormal = texelFetch(sGBufEyeNormal, pixel, 0);
}
