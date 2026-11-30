#include "i_luma.glsl"
#include "u_screeneffect.glsl"

uniform sampler2D sMainTex;

noperspective in vec2 fragUV1;

out vec4 fragColor;

void main() {
    vec4 center = texture(sMainTex, fragUV1);
    vec3 north = textureOffset(sMainTex, fragUV1, ivec2(0, 1)).rgb;
    vec3 south = textureOffset(sMainTex, fragUV1, ivec2(0, -1)).rgb;
    vec3 east = textureOffset(sMainTex, fragUV1, ivec2(1, 0)).rgb;
    vec3 west = textureOffset(sMainTex, fragUV1, ivec2(-1, 0)).rgb;
    vec3 average = (north + south + east + west) * 0.25;
    vec3 highPass = center.rgb - average;

    float localContrast = max(
        max(abs(rgbToLuma(center.rgb) - rgbToLuma(north)), abs(rgbToLuma(center.rgb) - rgbToLuma(south))),
        max(abs(rgbToLuma(center.rgb) - rgbToLuma(east)), abs(rgbToLuma(center.rgb) - rgbToLuma(west))));
    float edgeLimit = 1.0 - smoothstep(0.08, 0.35, localContrast);
    float gain = min(0.15, 0.15 * edgeLimit);
    vec3 sharpened = center.rgb + clamp(highPass, vec3(-0.25), vec3(0.25)) * gain;
    fragColor = vec4(clamp(sharpened, vec3(0.0), vec3(1.0)), center.a);
}
