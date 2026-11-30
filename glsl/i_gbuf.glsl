const int GEOMETRY_FEATURE_ENVMAP = 1 << 0;
const int GEOMETRY_FEATURE_SHADOWS = 1 << 1;
const int GEOMETRY_FEATURE_FOG = 1 << 2;
const int GEOMETRY_FEATURE_LIGHTMAP = 1 << 3;

float packGeometryFeatures(bool envmap, bool shadows, bool fog, bool lightmap) {
    int mask = 0;
    mask |= int(envmap) * GEOMETRY_FEATURE_ENVMAP;
    mask |= int(shadows) * GEOMETRY_FEATURE_SHADOWS;
    mask |= int(fog) * GEOMETRY_FEATURE_FOG;
    mask |= int(lightmap) * GEOMETRY_FEATURE_LIGHTMAP;
    return mask / 255.0;
}

void unpackGeometryFeatures(float mask,
                            out bool envmap,
                            out bool shadows,
                            out bool fog,
                            out bool lightmap) {
    int imask = int(round(mask * 255.0));
    envmap = (imask & GEOMETRY_FEATURE_ENVMAP) != 0;
    shadows = (imask & GEOMETRY_FEATURE_SHADOWS) != 0;
    fog = (imask & GEOMETRY_FEATURE_FOG) != 0;
    lightmap = (imask & GEOMETRY_FEATURE_LIGHTMAP) != 0;
}

// Metallic rides in the high nibble of the lightmap alpha, next to the feature bits (modern lighting only).
float packGeometryMetallic(float metallic) {
    return float(int(round(clamp(metallic, 0.0, 1.0) * 15.0)) << 4) / 255.0;
}

float unpackGeometryMetallic(float mask) {
    return float((int(round(mask * 255.0)) >> 4) & 15) / 15.0;
}
