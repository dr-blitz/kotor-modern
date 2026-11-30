// Mirrors include/reone/graphics/materialguess.h. diffuse is the texture sample as authored (gamma encoded).
// envmapped: the surface has an environment map, and its diffuse alpha is the reflection mask (reflectivity = 1 - alpha,
// as in f_rtr_opaqmodel.glsl). Returns x = roughness, y = metallic.
vec2 guessMaterial(vec4 diffuse, bool envmapped, bool bumpyShiny) {
    if (envmapped) {
        float reflectivity = clamp(1.0 - diffuse.a, 0.0, 1.0);
        float mx = max(diffuse.r, max(diffuse.g, diffuse.b));
        float mn = min(diffuse.r, min(diffuse.g, diffuse.b));
        float saturation = mx > 0.0 ? (mx - mn) / mx : 0.0;
        return vec2(mix(0.9, 0.12, reflectivity), 0.6 * reflectivity * (1.0 - saturation));
    }
    if (bumpyShiny) {
        return vec2(0.45, 0.0);
    }
    return vec2(0.9 - 0.15 * dot(diffuse.rgb, vec3(0.299, 0.587, 0.114)), 0.0);
}

// Perturbs the world normal by the screen-space gradient of the diffuse luminance, with the same dFdx/dFdy
// height-to-normal idea as normalFromBumpMap but without a tangent frame (these meshes have none).
vec3 detailNormal(vec3 N, vec3 worldPos, float height, float strength) {
    vec3 dpdx = dFdx(worldPos);
    vec3 dpdy = dFdy(worldPos);
    vec3 r1 = cross(dpdy, N);
    vec3 r2 = cross(N, dpdx);
    float det = dot(dpdx, r1);
    vec3 grad = sign(det) * (dFdx(height) * r1 + dFdy(height) * r2);
    return normalize(abs(det) * N - strength * grad);
}
