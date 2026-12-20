const int LIGHT_DYNAMIC_TYPE_ALL = 1;
const int LIGHT_DYNAMIC_TYPE_DYNAMIC_ONLY = 2;

float lightAttenuationQuadratic(Light light, float distance) {
    return pow(light.radius, 2.0) / pow(light.radius + distance, 2.0);
}

// Preserves the KOTOR world-scale falloff curve while smoothly windowing to zero at light.radius.
float lightAttenuationModern(Light light, float distance) {
    float d = distance / max(light.radius, 0.001);
    float base = 1.0 / pow(1.0 + d, 2.0);
    float d4 = pow(clamp(d, 0.0, 1.0), 4.0);
    float window = pow(max(0.0, 1.0 - d4), 2.0);
    return base * window;
}

// A light shines at its colour times its multiplier, or, on a surface whose
// lights are unscaled, times only how far it has faded in.
float lightScale(Light light, bool unscaled) {
    return unscaled ? light.fade : light.multiplier;
}
