#include "i_luma.glsl"

uniform sampler2D sMainTex;
uniform float uBloomThreshold;

noperspective in vec2 fragUV1;

out vec4 fragColor;

void main() {
    vec4 scene = texture(sMainTex, fragUV1);
    float brightness = rgbToLuma(scene.rgb);
    float knee = max(uBloomThreshold * 0.5, 0.0001);
    float soft = clamp(brightness - uBloomThreshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 0.0001);
    float contribution = max(brightness - uBloomThreshold, soft) / max(brightness, 0.0001);
    fragColor = vec4(scene.rgb * contribution, 1.0);
}
