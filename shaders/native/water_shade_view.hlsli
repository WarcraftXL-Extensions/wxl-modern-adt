// SPDX-License-Identifier: GPL-3.0-or-later
// The water shading pass's view helpers (water_shade.hlsl): converts raw depth to linear depth and to world positions
// and projects world positions back to pixels, samples the wave atlas and the pre-water scene colour, evaluates the
// retail depth colour curve, the sky dome, and the rendered skybox that a reflected ray finds on screen.

#ifndef WXL_MODERN_ADT_NATIVE_WATER_SHADE_VIEW_HLSLI
#define WXL_MODERN_ADT_NATIVE_WATER_SHADE_VIEW_HLSLI

#include "water.hlsli"

float4 MulRow(float4 v, float4 r0, float4 r1, float4 r2, float4 r3)
{
    return v.x * r0 + v.y * r1 + v.z * r2 + v.w * r3;
}

float RawToNdc(float raw, float4 depthRange)
{
    return (raw - depthRange.x) / max(depthRange.y - depthRange.x, 1.0e-6);
}

float NdcToLinearZ(float ndcZ, float4 depthRange)
{
    if (ndcZ >= 0.99999) {
        return WATER_SKY_Z;
    }
    const float denom = ndcZ - depthRange.w;
    if (abs(denom) < 1.0e-7) {
        return WATER_SKY_Z;
    }
    const float z = depthRange.z / denom;
    return (z > 0.0 && z < WATER_SKY_Z) ? z : WATER_SKY_Z;
}

float RawToLinearZ(float raw, float4 depthRange)
{
    return NdcToLinearZ(RawToNdc(raw, depthRange), depthRange);
}

float3 PixelRawToWorld(float2 px, float raw, float4 viewport, float4 depthRange,
                       float4 inv0, float4 inv1, float4 inv2, float4 inv3)
{
    const float ndcX = 2.0 * (px.x - viewport.x) / max(viewport.z, 1.0) - 1.0;
    const float ndcY = 1.0 - 2.0 * (px.y - viewport.y) / max(viewport.w, 1.0);
    const float ndcZ = RawToNdc(raw, depthRange);
    const float4 clip = MulRow(float4(ndcX, ndcY, ndcZ, 1.0), inv0, inv1, inv2, inv3);
    return clip.xyz / max(abs(clip.w), 1.0e-7) * (clip.w < 0.0 ? -1.0 : 1.0);
}

bool ProjectWorldToPixel(float3 worldPos, float4 viewport, float4 depthRange,
                         float4 vp0, float4 vp1, float4 vp2, float4 vp3,
                         out float2 outPx, out float outLinearZ)
{
    const float4 clip = MulRow(float4(worldPos, 1.0), vp0, vp1, vp2, vp3);
    if (clip.w <= 1.0e-4) {
        outPx = float2(-1.0, -1.0);
        outLinearZ = WATER_SKY_Z;
        return false;
    }
    const float invW = 1.0 / clip.w;
    const float3 ndc = clip.xyz * invW;
    outPx.x = viewport.x + (ndc.x * 0.5 + 0.5) * viewport.z;
    outPx.y = viewport.y + (0.5 - ndc.y * 0.5) * viewport.w;
    outLinearZ = NdcToLinearZ(ndc.z, depthRange);
    return ndc.x >= -1.0 && ndc.x <= 1.0 && ndc.y >= -1.0 && ndc.y <= 1.0 && ndc.z >= 0.0 && ndc.z <= 1.0;
}

float4 SampleNoise(float2 uv)
{
    Texture2D tex = g_textures[NonUniformResourceIndex(g_push.inputs[0] & 0xFFFFu)];
    SamplerState smp = g_samplers[NonUniformResourceIndex(g_push.inputs[0] >> 16)];
    return tex.SampleLevel(smp, uv, 0.0);
}

float3 SampleScene(float2 uv)
{
    Texture2D tex = g_textures[NonUniformResourceIndex(g_push.scene & 0xFFFFu)];
    SamplerState smp = g_samplers[NonUniformResourceIndex(g_push.scene >> 16)];
    return tex.SampleLevel(smp, saturate(uv), 0.0).rgb;
}

float CubicCurve(float4 c, float t)
{
    return saturate(((c.w * t + c.z) * t + c.y) * t + c.x);
}

float3 EvalSkyDome(float3 dir, float3 sunDir, float3 sunColor,
                   float3 skyTop, float3 skyMid, float3 skyBand, float3 skyFog,
                   float3 cloudCol, float cloudDensity, float seconds)
{
    const float h = saturate(dir.z);
    float3 col = lerp(skyFog, skyBand, smoothstep(0.0, 0.16, h));
    col = lerp(col, skyMid, smoothstep(0.12, 0.46, h));
    col = lerp(col, skyTop, smoothstep(0.40, 0.92, h));

    const float sunCos = saturate(dot(dir, sunDir));
    // Soft drifting virtual skybox cloud deck reflected on puddles and off-screen zenith sky.
    if (cloudDensity > 0.01 && h > 0.02) {
        const float2 cloudUv = dir.xy / (h + 0.28) * 0.18;
        const float2 cloudUv2 = float2(cloudUv.x * 0.618 - cloudUv.y * 0.786,
                                       cloudUv.x * 0.786 + cloudUv.y * 0.618) * 2.13;
        const float c1 = SampleNoise(cloudUv + float2(seconds * 0.0045, seconds * 0.0018)).a;
        const float c2 = SampleNoise(cloudUv2 + float2(-seconds * 0.0032, seconds * 0.0028)).a;
        const float cloudField = c1 * 0.65 + c2 * 0.35;
        const float cloudMask = smoothstep(0.36, 0.78, cloudField) * smoothstep(0.02, 0.24, h);
        const float silver = pow(sunCos, 6.0) * 0.35 * saturate(sunDir.z * 3.0 + 0.25);
        const float3 litCloud = cloudCol + sunColor * silver;
        col = lerp(col, litCloud, saturate(cloudMask * cloudDensity * 0.58));
    }

    const float sunGlow = pow(sunCos, 24.0) * 0.32 + pow(sunCos, 160.0) * 0.58;
    col += sunColor * sunGlow * saturate(sunDir.z * 3.0 + 0.25);
    return col;
}

// Samples the actual rendered 3D skybox directly from the pre-water scene colour whenever the reflected sky ray
// lands on a sky pixel on screen, and softly matches the upper viewport sky strip when the ray aims just above it.
float4 SampleLiveSkybox(float3 worldWater, float3 R, float4 viewport, float4 depthRange,
                        float4 vp0, float4 vp1, float4 vp2, float4 vp3,
                        uint64_t seabedAddr, uint2 halfDims, uint2 fullDims, float2 targetSize)
{
    const float3 farSkyPos = worldWater + R * 900.0;
    const float4 clip = MulRow(float4(farSkyPos, 1.0), vp0, vp1, vp2, vp3);
    if (clip.w <= 1.0e-4) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const float3 ndc = clip.xyz / clip.w;
    const float2 skyPx = float2(viewport.x + (ndc.x * 0.5 + 0.5) * viewport.z,
                                viewport.y + (0.5 - ndc.y * 0.5) * viewport.w);
    const float2 vpLocal = (skyPx - viewport.xy) / max(viewport.zw, float2(1.0, 1.0));
    const float edgeX = smoothstep(0.0, 0.14, vpLocal.x) * smoothstep(1.0, 0.86, vpLocal.x);

    // Case 1: Reflected sky direction is directly inside the viewport and hits an actual rendered skybox pixel.
    if (ndc.x >= -1.0 && ndc.x <= 1.0 && ndc.y >= -1.0 && ndc.y <= 1.0 && ndc.z >= 0.0 && ndc.z <= 1.0) {
        const int2 sPx = clamp(int2(skyPx), int2(0, 0), int2(fullDims) - 1);
        const float sZ = RawToLinearZ(LoadSeabedRaw(seabedAddr, halfDims, uint2(sPx)), depthRange);
        if (sZ >= WATER_SKY_Z * 0.5) {
            const float2 skyUv = skyPx / targetSize;
            const float2 bStep = 1.6 / targetSize;
            float3 col = SampleScene(skyUv) * 0.40;
            col += SampleScene(skyUv + float2(bStep.x, 0.0)) * 0.15;
            col += SampleScene(skyUv - float2(bStep.x, 0.0)) * 0.15;
            col += SampleScene(skyUv + float2(0.0, bStep.y)) * 0.15;
            col += SampleScene(skyUv - float2(0.0, bStep.y)) * 0.15;
            const float edgeY = smoothstep(0.0, 0.12, vpLocal.y) * smoothstep(1.0, 0.88, vpLocal.y);
            return float4(col, saturate(edgeX * edgeY * 0.92));
        }
    }

    // Case 2: Reflected sky aims just above the top of the viewport; gently sample the top visible skybox strip
    // at the matching horizontal coordinate so on-screen skybox blends seamlessly into the off-screen sky dome.
    if (vpLocal.y < 0.0 && vpLocal.y > -0.75 && edgeX > 0.01) {
        const float2 stripPx = float2(clamp(skyPx.x, viewport.x + 2.0, viewport.x + viewport.z - 2.0),
                                      viewport.y + viewport.w * 0.04);
        const int2 sPx = clamp(int2(stripPx), int2(0, 0), int2(fullDims) - 1);
        const float sZ = RawToLinearZ(LoadSeabedRaw(seabedAddr, halfDims, uint2(sPx)), depthRange);
        if (sZ >= WATER_SKY_Z * 0.5) {
            const float3 stripCol = SampleScene(stripPx / targetSize);
            const float aboveFade = (1.0 - smoothstep(0.0, 0.75, -vpLocal.y));
            return float4(stripCol, saturate(edgeX * aboveFade * 0.42));
        }
    }
    return float4(0.0, 0.0, 0.0, 0.0);
}

#endif
