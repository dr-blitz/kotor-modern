#include "u_screeneffect.glsl"

uniform sampler2D sGBufDepth;

noperspective in vec2 fragUV1;

out vec4 fragVelocity;

// Fills the pixels no opaque geometry wrote (sky, background) with the camera's own motion.
// Mirrors reprojectVelocity in graphics/velocity.h.
void main() {
    float depth = texture(sGBufDepth, fragUV1).r;
    if (depth < 1.0) {
        discard;
    }
    vec4 world = uViewProjectionInv * vec4(vec3(fragUV1, depth) * 2.0 - 1.0, 1.0);
    world /= world.w;
    vec4 prev = uPrevViewProjection * world;
    fragVelocity = vec4(fragUV1 - (prev.xy / prev.w * 0.5 + 0.5), 0.0, 1.0);
}
