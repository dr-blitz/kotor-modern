// Screen-space motion in UV units (+y up): where a point is now minus where it was in the previous frame.
// Mirrors motionVector in graphics/velocity.h.
vec2 motionVector(vec4 clip, vec4 prevClip) {
    if (clip.w <= 0.0 || prevClip.w <= 0.0) {
        return vec2(0.0); // behind the camera in either frame
    }
    return (clip.xy / clip.w - prevClip.xy / prevClip.w) * 0.5;
}

// For geometry that does not move on its own, the camera accounts for all of it.
vec2 cameraMotionVector(vec4 worldPos) {
    return motionVector(uCameraViewProjection * worldPos, uPrevCameraViewProjection * worldPos);
}
