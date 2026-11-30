// Edge-stopping weight between two G-buffer samples: depth relative to distance, and normal agreement
// (a soft falloff, since the G-buffer normals carry per-texel detail).
float giEdgeWeight(float z0, vec3 n0, float z1, vec3 n1) {
    float dz = abs(z0 - z1) / max(0.1, 0.05 * abs(z0));
    return exp(-dz * dz) * pow(max(dot(n0, n1), 0.0), 2.0) + 1e-4;
}

// Joint bilateral upsample of the half-resolution bounce light to the full-resolution texel px.
// Half texel p stands for the full-resolution texel 2p, which is where its depth and normal are read.
vec3 upsampleGI(sampler2D giTex, sampler2D depthTex, sampler2D normalTex, ivec2 px, float z0, vec3 n0) {
    ivec2 hs = textureSize(giTex, 0);
    vec2 hp = (vec2(px) + 0.5) * 0.5 - 0.5;
    ivec2 base = ivec2(floor(hp));
    vec2 f = hp - vec2(base);
    vec3 sum = vec3(0.0);
    float wsum = 0.0;
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
            ivec2 p = clamp(base + ivec2(i, j), ivec2(0), hs - 1);
            ivec2 fp = p * 2;
            if (texelFetch(depthTex, fp, 0).r >= 1.0) {
                continue;
            }
            float zq = reconstructViewPosFetch(fp, depthTex).z;
            vec3 nq = normalize(2.0 * texelFetch(normalTex, fp, 0).xyz - 1.0);
            float bw = (i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y);
            float w = bw * giEdgeWeight(z0, n0, zq, nq);
            sum += texelFetch(giTex, p, 0).rgb * w;
            wsum += w;
        }
    }
    return wsum > 1e-6 ? sum / wsum : vec3(0.0);
}
