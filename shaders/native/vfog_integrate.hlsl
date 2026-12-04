// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fog's integration (shaders/native/volumetric.hlsli): front to back along each column of froxels, the
// light gathered from the eye and the share of the scene left, written at each slice for its far side. Each slice's light
// is integrated over its length as a constant medium (S += T L (1 - exp(-sigma d)) / sigma, T *= exp(-sigma d): the
// energy-conserving step of Hillaire, "Physically based and unified volumetric rendering in Frostbite", 2015); d the slice's
// length along the column's ray, the view depth's times the ray's length at z 1.
//
// Inputs: 0 the integrated volume (volume 4, by address), 1 this frame's media (volume 2 or 3, by address). Groups:
// ceil(fx / 8) x ceil(fy / 8) x 1 of 8 x 8 x 1.

#include "volumetric.hlsli"

float3 EvalFroxelLamps(float3 worldPos, float3 rayDir, uint lampCount)
{
    float3 sum = 0.0;
    for (uint i = 0; i < lampCount; ++i) {
        const uint base = VFOG_ROWS + i * 4u;
        const float4 r0 = Row(base + 0u);
        const float4 r1 = Row(base + 1u);
        const float4 r2 = Row(base + 2u);
        const float4 r3 = Row(base + 3u);
        const float3 toLight = r0.xyz - worldPos;
        const float d2 = dot(toLight, toLight);
        const float d = sqrt(max(d2, 1.0e-6));
        const float w = 1.0 - smoothstep(0.0, 1.0, saturate(d * r0.w - 3.0));
        if (w <= 0.001) {
            continue;
        }
        float cone = 1.0;
        if (r1.w > 0.0 || r3.w > 0.0) {
            const float cosAngle = dot(-toLight / d, r3.xyz);
            cone = smoothstep(r3.w, max(r1.w, r3.w + 1.0e-4), cosAngle);
            if (cone <= 0.001) {
                continue;
            }
        }
        const float denom = max(r2.x + r2.y * d + r2.z * d2, 0.25);
        // Mild forward-biased Mie phase gives lamps warm glowing volumetric halos in fog & mist.
        const float cosTheta = dot(rayDir, toLight / d);
        const float phase = 0.55 + 0.45 * saturate(0.5 + 0.5 * cosTheta);
        sum += r1.rgb * (w * cone * phase / denom);
    }
    return min(sum, float3(2.2, 2.2, 2.2));
}

[numthreads(8, 8, 1)]
void CsMain(uint3 id : SV_DispatchThreadID)
{
    if (!ParamsHold(VFOG_ROWS) || g_push.buffers[0] == 0 || g_push.buffers[1] == 0) {
        return;
    }
    const float4 grid = Row(21);
    const uint3 size = uint3(grid.xyz);
    if (id.x >= size.x || id.y >= size.y) {
        return;
    }
    const float4 lens = Row(15);
    const float4 slices = Row(22);
    const float2 w = (float2(id.xy) + 0.5) / float2(size.xy);
    const float3 viewRay = ViewRay(w, lens);
    const float k = length(viewRay);

    const float lampMode = Row(40).w;
    bool useSharedLamps = false;
    uint64_t sharedLightsAddr = 0;
    uint sharedLightCount = 0u;
    uint sharedLightStride = NATIVE_LIGHT_STRIDE_BYTES;
    if (lampMode < -0.5) {
        const uint4 frameState = NativeFrameLoadWords(g_push.params, g_push.paramBytes, RENDER_NATIVE_FRAME_STATE);
        if ((frameState.x & RENDER_NATIVE_FRAME_LIGHTS) != 0u) {
            const uint4 lightsRow = NativeFrameLoadWords(g_push.params, g_push.paramBytes, RENDER_NATIVE_FRAME_LIGHTS_ROW);
            sharedLightsAddr = NativeLightsAddrFromRow(lightsRow);
            sharedLightCount = lightsRow.z;
            sharedLightStride = lightsRow.w;
            useSharedLamps = (sharedLightsAddr != 0 && sharedLightCount > 0u);
        }
    }
    const uint lampCount = (!useSharedLamps && lampMode > 0.5) ? min(uint(lampMode + 0.5), 52u) : 0u;
    const bool hasLegacyLamps = (lampCount > 0u) && ParamsHold(VFOG_ROWS + lampCount * 4u);
    const bool hasLamps = useSharedLamps || hasLegacyLamps;
    const float3 camera = Row(20).xyz;
    const float3 rayWorld = viewRay.x * Row(17).xyz + viewRay.y * Row(18).xyz + viewRay.z * Row(19).xyz;
    const float3 rayDir = normalize(rayWorld);

    float3 gathered = 0.0;
    float left = 1.0;
    float near = slices.x;
    for (uint s = 0; s < size.z; ++s) {
        const uint index = id.x + size.x * (id.y + size.y * s);
        float4 media = UnpackHalf4(vk::RawBufferLoad<uint2>(g_push.buffers[1] + 8u * index, 8));
        const float far = SliceDepth(s + 1.0, slices, grid.z);
        const float zMid = 0.5 * (near + far);
        const float d = (far - near) * k;
        near = far;
        const float sigma = max(media.a, 0.0);
        if (sigma > 1.0e-7) {
            if (hasLamps && zMid < 210.0) {
                const float3 pWorld = camera + rayWorld * zMid;
                const float3 lampRgb = useSharedLamps
                    ? EvalFroxelSharedLamps(pWorld, rayDir, sharedLightsAddr, sharedLightCount, sharedLightStride)
                    : EvalFroxelLamps(pWorld, rayDir, lampCount);
                media.rgb += lampRgb * (sigma * 0.72);
            }
            const float through = exp(-sigma * d);
            gathered += left * media.rgb * (1.0 - through) / sigma;
            left *= through;
        }
        vk::RawBufferStore<uint2>(g_push.buffers[0] + 8u * index, PackHalf4(float4(gathered, left)), 8);
    }
}
