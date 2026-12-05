// Regenerate rtshadows_cs.h: <WindowsSdk>\bin\<version>\x64\dxc.exe -T cs_6_5 -E main -O3 -Fh src/libs/graphics/rtshadows_cs.h -Vn kRtShadowsCSBytecode src/libs/graphics/shaders/rtshadows.hlsl
cbuffer Constants : register(b0) {
    float4x4 invViewProj;
    float4x4 viewInv;
    uint2 size;
    uint lightCount;
    uint frameIndex;
    float4 lightPosRadius[4];
};

RaytracingAccelerationStructure tlas : register(t0);
Texture2D<float> depthIn : register(t1);
Texture2D<float4> normalIn : register(t2);
RWTexture2D<float4> shadowOut : register(u0);

[numthreads(8, 8, 1)]
void main(uint3 dispatchThreadId : SV_DispatchThreadID) {
    uint2 tid = dispatchThreadId.xy;
    if (tid.x >= size.x || tid.y >= size.y) {
        return;
    }

    float depth = depthIn.Load(int3(tid, 0));
    if (depth >= 1.0) {
        shadowOut[tid] = float4(1.0, 1.0, 1.0, 1.0);
        return;
    }

    float2 uv = (float2(tid) + 0.5) / float2(size);
    float4 ndc = float4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    float4 worldH = mul(invViewProj, ndc);
    float3 worldPos = worldH.xyz / worldH.w;

    float3 eyeN = normalIn.Load(int3(tid, 0)).xyz * 2.0 - 1.0;
    float3 worldNVec = mul((float3x3)viewInv, eyeN);
    float normalLen = length(worldNVec);
    float3 worldN = normalLen > 1e-6 ? (worldNVec / normalLen) : float3(0.0, 0.0, 1.0);

    float vis[4] = {1.0, 1.0, 1.0, 1.0};

    // Interleaved gradient noise with temporal golden-angle rotation.
    float2 noisePos = float2(tid) + float(frameIndex & 63u) * 5.588238;
    float ign = frac(52.9829189 * frac(dot(noisePos, float2(0.06711056, 0.00583715))));
    float baseAngle = ign * 6.283185307 + float(frameIndex & 63u) * 2.39996323;

    const uint kSamples = 2u;
    uint count = min(lightCount, 4u);

    for (uint li = 0u; li < count; ++li) {
        float3 lightPos = lightPosRadius[li].xyz;
        float radius = lightPosRadius[li].w;
        float3 toLight = lightPos - worldPos;
        float dist = length(toLight);
        float3 L = toLight / max(dist, 1e-4);

        if (dist >= radius || dot(worldN, L) <= 0.0 || dist <= 0.16) {
            continue;
        }

        float3 up = abs(L.z) < 0.999 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
        float3 tangent = normalize(cross(up, L));
        float3 bitangent = cross(L, tangent);

        float diskRadius = min(0.06, radius * 0.015);
        uint totalHits = 0u;

        for (uint si = 0u; si < kSamples; ++si) {
            float r = sqrt((float(si) + 0.5) / float(kSamples));
            float angle = baseAngle + float(si) * 2.39996323;
            float sinA;
            float cosA;
            sincos(angle, sinA, cosA);

            float3 target = lightPos + (tangent * cosA + bitangent * sinA) * (r * diskRadius);
            float3 origin = worldPos + worldN * 0.04;
            float3 rayVec = target - origin;
            float rayDist = length(rayVec);
            if (rayDist <= 0.16) {
                continue;
            }

            RayDesc ray;
            ray.Origin = origin;
            ray.Direction = rayVec / rayDist;
            ray.TMin = 0.02;
            ray.TMax = max(0.02, rayDist - 0.14);

            RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> q;
            q.TraceRayInline(tlas, RAY_FLAG_NONE, 0xFF, ray);
            while (q.Proceed()) {}
            if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT) {
                totalHits++;
            }
        }

        vis[li] = 1.0 - (float(totalHits) / float(kSamples));
    }

    shadowOut[tid] = float4(vis[0], vis[1], vis[2], vis[3]);
}
