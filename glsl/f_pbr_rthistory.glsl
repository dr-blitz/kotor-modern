#include "u_screeneffect.glsl"
#include "i_coords.glsl"

uniform sampler2D sMainTex;
uniform sampler2D sGBufDepth;

layout(location = 0) out vec4 fragRtHistory;

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = texelFetch(sGBufDepth, pixel, 0).r;
    float dist = depth < 1.0 ? -reconstructViewPosFetch(pixel, sGBufDepth).z : 0.0;
    vec3 color = texelFetch(sMainTex, pixel, 0).rgb;
    fragRtHistory = vec4(color, dist);
}
