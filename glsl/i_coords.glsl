// The view position of one texel, for passes that read the G-buffer without filtering.
vec3 reconstructViewPosFetch(ivec2 px, sampler2D depthTex) {
    vec2 uv = (vec2(px) + 0.5) / vec2(textureSize(depthTex, 0));
    vec3 ndcPos = 2.0 * vec3(uv, texelFetch(depthTex, px, 0).r) - vec3(1.0);
    vec4 viewPos = uProjectionInv * vec4(ndcPos, 1.0);
    return viewPos.xyz / viewPos.w;
}

vec3 reconstructViewPos(vec2 uv, sampler2D depthTex) {
    float depthSample = texture(depthTex, uv).r;
    vec3 ndcPos = 2.0 * vec3(uv, depthSample) - vec3(1.0);
    vec4 viewPos = uProjectionInv * vec4(ndcPos, 1.0);
    viewPos /= viewPos.w;
    return viewPos.xyz;
}
