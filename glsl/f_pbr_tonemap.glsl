#include "u_screeneffect.glsl"

#include "i_gamma.glsl"

uniform sampler2D sMainTex;
uniform sampler2D sAutoExposure;

noperspective in vec2 fragUV1;

out vec4 fragColor;

// Mirrors tonemap in graphics/tonemap.h: ACES fitted curve (Narkowicz), then gamma.
void main() {
    vec4 hdr = texture(sMainTex, fragUV1);
    float adaptedEv = uAutoExposureEnabled > 0.5 ? textureLod(sAutoExposure, vec2(0.5), 0.0).r : 0.0;
    vec3 x = max(hdr.rgb, vec3(0.0)) * exp2(adaptedEv + uExposure) * 0.8;
    vec3 mapped = clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
    fragColor = vec4(linearToGamma(mapped), hdr.a);
}
