uniform sampler2D sMainTex;
uniform sampler2D sBloomTex;
uniform float uBloomIntensity;

noperspective in vec2 fragUV1;

out vec4 fragColor;

void main() {
    vec4 scene = texture(sMainTex, fragUV1);
    vec3 bloom = texture(sBloomTex, fragUV1).rgb;
    fragColor = vec4(scene.rgb + bloom * uBloomIntensity, scene.a);
}
