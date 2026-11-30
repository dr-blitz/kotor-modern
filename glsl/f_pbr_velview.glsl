#include "u_screeneffect.glsl"

uniform sampler2D sVelocity;

noperspective in vec2 fragUV1;

out vec4 fragColor;

// Shows the velocity buffer as colour; abs keeps both directions visible.
void main() {
    fragColor = vec4(abs(texture(sVelocity, fragUV1).rg) * uVelocityDebugGain, 0.0, 1.0);
}
