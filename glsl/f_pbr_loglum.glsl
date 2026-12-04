uniform sampler2D sMainTex;

noperspective in vec2 fragUV1;

layout(location = 0) out float fragLogLuminance;

const float MIN_LOG_LUM = -14.0;
const float MAX_LOG_LUM = 14.0;

void main() {
    vec3 color = texture(sMainTex, fragUV1).rgb;
    float lum = dot(max(color, vec3(0.0)), vec3(0.2126, 0.7152, 0.0722));
    if (isnan(lum) || isinf(lum)) {
        lum = 0.18;
    }
    fragLogLuminance = clamp(log2(max(lum, 1e-4)), MIN_LOG_LUM, MAX_LOG_LUM);
}
