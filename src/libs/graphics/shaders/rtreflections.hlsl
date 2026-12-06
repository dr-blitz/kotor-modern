// Regenerate rtreflections_cs.h: <WindowsSdk>\bin\<version>\x64\dxc.exe -T cs_6_5 -E main -O3 -Fh src/libs/graphics/rtreflections_cs.h -Vn kRtReflectionsCSBytecode src/libs/graphics/shaders/rtreflections.hlsl
struct RtInstanceMaterial {
    float4 baseColor;
    float4 emissive;
};

cbuffer ReflectionConstants : register(b0) {
    float4x4 invViewProj;
    float4x4 viewInv;
    float4x4 prevViewProj;
    float4x4 prevView;
    float4 cameraPos;    // xyz = camera world pos, w = maxRoughness
    float4 worldAmbient; // rgb = ambient tint, w = hasLitHistory (> 0.5)
    uint2 size;
    uint frameIndex;
    uint instanceCount;
};

RaytracingAccelerationStructure tlas : register(t0);
Texture2D<float> depthIn : register(t1);
Texture2D<float4> normalIn : register(t2);
Texture2D<float4> litHistoryIn : register(t3);
StructuredBuffer<RtInstanceMaterial> instanceMaterials : register(t4);
RWTexture2D<float4> reflectOut : register(u1);

[numthreads(8, 8, 1)]
void main(uint3 dispatchThreadId : SV_DispatchThreadID) {
    uint2 tid = dispatchThreadId.xy;
    if (tid.x >= size.x || tid.y >= size.y) {
        return;
    }

    float depth = depthIn.Load(int3(tid, 0));
    float4 nSample = normalIn.Load(int3(tid, 0));
    float roughness = nSample.a;
    if (depth >= 1.0 || roughness <= 0.001 || roughness > cameraPos.w) {
        reflectOut[tid] = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    float2 uv = (float2(tid) + 0.5) / float2(size);
    float4 ndc = float4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    float4 worldH = mul(invViewProj, ndc);
    float3 worldPos = worldH.xyz / worldH.w;

    float3 eyeN = nSample.xyz * 2.0 - 1.0;
    float3 worldNVec = mul((float3x3)viewInv, eyeN);
    float normalLen = length(worldNVec);
    float3 worldN = normalLen > 1e-6 ? (worldNVec / normalLen) : float3(0.0, 0.0, 1.0);

    float3 toCam = cameraPos.xyz - worldPos;
    float toCamLen = length(toCam);
    float3 V = toCamLen > 1e-6 ? (toCam / toCamLen) : float3(0.0, 0.0, 1.0);
    float3 R = reflect(-V, worldN);
    if (dot(R, worldN) <= 0.0) {
        reflectOut[tid] = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    // Interleaved gradient noise with temporal golden-angle rotation.
    float2 noisePos = float2(tid) + float(frameIndex & 63u) * 5.588238;
    float ign = frac(52.9829189 * frac(dot(noisePos, float2(0.06711056, 0.00583715))));
    float angle = ign * 6.283185307 + float(frameIndex & 63u) * 2.39996323;
    float sinA;
    float cosA;
    sincos(angle, sinA, cosA);

    float3 up = abs(R.z) < 0.999 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
    float3 tangent = normalize(cross(up, R));
    float3 bitangent = cross(R, tangent);

    float jitterScale = roughness * roughness * 0.25;
    float3 rayDir = normalize(R + (tangent * cosA + bitangent * sinA) * jitterScale);
    if (dot(rayDir, worldN) <= 0.02) {
        rayDir = R;
    }

    RayDesc ray;
    ray.Origin = worldPos + worldN * 0.03;
    ray.Direction = rayDir;
    ray.TMin = 0.02;
    ray.TMax = 80.0;

    RayQuery<RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> q;
    q.TraceRayInline(tlas, RAY_FLAG_NONE, 0xFF, ray);
    while (q.Proceed()) {}

    if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT) {
        float3 hitPos = ray.Origin + ray.Direction * q.CommittedRayT();
        float conf = 0.65;
        float3 hitColor;
        if (instanceCount > 0u) {
            uint idx = min(q.CommittedInstanceID(), instanceCount - 1u);
            RtInstanceMaterial mat = instanceMaterials[idx];
            hitColor = mat.baseColor.rgb * max(worldAmbient.rgb, float3(0.15, 0.15, 0.15)) + mat.emissive.rgb;
        } else {
            hitColor = worldAmbient.rgb * 0.35;
        }

        if (worldAmbient.w > 0.5) {
            float4 prevClip = mul(prevViewProj, float4(hitPos, 1.0));
            if (prevClip.w > 1e-4) {
                float2 prevUV = (prevClip.xy / prevClip.w) * 0.5 + 0.5;
                if (all(prevUV >= 0.0) && all(prevUV <= 1.0)) {
                    int2 px = clamp(int2(prevUV * float2(size)), int2(0, 0), int2(size) - 1);
                    float4 hist = litHistoryIn.Load(int3(px, 0));
                    float prevDist = -mul(prevView, float4(hitPos, 1.0)).z;
                    if (hist.a > 0.0 && abs(hist.a - prevDist) <= max(0.45, 0.10 * prevDist)) {
                        hitColor = min(hist.rgb, float3(8.0, 8.0, 8.0));
                        conf = 1.0;
                    }
                }
            }
        }

        float distFade = 1.0 - smoothstep(60.0, 80.0, q.CommittedRayT());
        float roughFade = 1.0 - smoothstep(0.12, cameraPos.w, roughness);
        reflectOut[tid] = float4(max(hitColor, float3(0.0, 0.0, 0.0)), clamp(conf * distFade * roughFade, 0.0, 1.0));
    } else {
        reflectOut[tid] = float4(0.0, 0.0, 0.0, 0.0);
    }
}
