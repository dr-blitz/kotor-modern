const int CONTACT_STEPS = 10;
const float CONTACT_LENGTH = 1.2;
const float CONTACT_THICKNESS = 0.4;

// Mirrors contactShadowEdgeFade in graphics/ssgi.h.
float contactShadowEdgeFade(vec2 uv) {
    vec2 edge = min(uv, 1.0 - uv);
    return clamp(min(edge.x, edge.y) / 0.05, 0.0, 1.0);
}

// Occlusion 0 to 1 of the light that is lightDist away along viewDir, by what the depth buffer holds
// within a short distance of viewPos. Positions and directions are in view space. Deterministic steps (no
// per-pixel jitter: without temporal accumulation that noise showed as hatching), samples that land on the
// origin's own neighbourhood are skipped (curved surfaces such as limbs hit themselves there), the bias grows
// with depth, and a hit is soft: weaker the further along the ray and the closer to the thickness limit.
float contactShadow(vec3 viewPos, vec3 viewDir, float lightDist, sampler2D depthTex) {
    float len = min(CONTACT_LENGTH, lightDist);
    vec2 size = vec2(textureSize(depthTex, 0));
    vec4 c0 = uProjection * vec4(viewPos, 1.0);
    vec2 originPx = (c0.xy / c0.w * 0.5 + 0.5) * size;
    float bias = 0.03 + 0.004 * abs(viewPos.z);
    float occlusion = 0.0;
    for (int s = 1; s <= CONTACT_STEPS; ++s) {
        float t = len * float(s) / float(CONTACT_STEPS);
        vec3 p = viewPos + viewDir * t;
        vec4 c = uProjection * vec4(p, 1.0);
        if (c.w <= 0.0) {
            break;
        }
        vec2 uv = c.xy / c.w * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0)))) {
            break;
        }
        vec2 pxf = uv * size;
        if (distance(pxf, originPx) < 2.5) {
            continue;
        }
        ivec2 px = ivec2(pxf);
        if (texelFetch(depthTex, px, 0).r >= 1.0) {
            continue;
        }
        float diff = reconstructViewPosFetch(px, depthTex).z - p.z;
        if (diff > bias + 0.1 * t && diff < CONTACT_THICKNESS) {
            float hit = (1.0 - t / len) * (1.0 - diff / CONTACT_THICKNESS);
            occlusion = max(occlusion, smoothstep(0.0, 0.35, hit));
        }
    }
    return occlusion * contactShadowEdgeFade(vec2(c0.xy / c0.w * 0.5 + 0.5));
}
