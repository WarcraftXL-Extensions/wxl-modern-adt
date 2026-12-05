// SPDX-License-Identifier: GPL-3.0-or-later
// The water shading pass's surface helpers (water_shade.hlsl): the per-pixel interleaved noise, the rain puddle ripples,
// the neighbourhood depth probe that tells shallow puddles from deep water, and the map lamps on the surface (from the
// parameter block's rows or from the frame's shared lights).

#ifndef WXL_MODERN_ADT_NATIVE_WATER_SHADE_SURFACE_HLSLI
#define WXL_MODERN_ADT_NATIVE_WATER_SHADE_SURFACE_HLSLI

#include "water_shade_view.hlsli"

float InterleavedNoise(float2 px)
{
    return frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715))));
}

float2 Hash22Simple(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.xx + p3.yz) * p3.zy);
}

// Sparse concentric micro-ripples on calm rain puddles (world-locked, zero camera-angle drift).
float2 PuddleRipples(float2 worldXY, float seconds)
{
    float2 grad = float2(0.0, 0.0);
    [unroll] for (uint layer = 0; layer < 2u; ++layer) {
        const float scale = (layer == 0u) ? 0.38 : 0.56;
        const float period = (layer == 0u) ? 4.8 : 6.1;
        const float2 p = worldXY * scale + float2(layer * 17.3, layer * 31.7);
        const float2 cell = floor(p);
        const float2 f = p - cell;

        const float2 h = Hash22Simple(cell + float2(layer * 13.0, 7.0));
        const float timeSlot = floor((seconds + h.x * period) / period);
        const float2 rnd = Hash22Simple(cell + timeSlot * 19.13 + layer * 41.0);
        // Only ~40% of cells spawn a ripple in a given cycle so puddles stay calm and natural.
        if (rnd.x > 0.42) {
            continue;
        }
        const float age = frac((seconds + h.x * period) / period);
        const float2 center = float2(0.22, 0.22) + rnd * 0.56;
        const float2 d = f - center;
        const float dist = length(d);
        const float radius = age * 0.42;
        const float ring = dist - radius;
        const float env = exp(-ring * ring * 180.0) * (1.0 - age) * (1.0 - age) * smoothstep(0.0, 0.06, age);
        const float wave = cos(ring * 42.0) * env;
        grad += (d / max(dist, 1.0e-3)) * (wave * 0.16);
    }
    return grad;
}

// Probes 8 neighboring water pixels across two wide world-scaled rings (3.5 yd and 8.0 yd) to distinguish
// shallow rain puddles from true deep-water lakes/rivers/ocean even when standing right at a gentle waterline.
float ProbeWaterMaxDepth(Texture2D depthTex, uint64_t seabedAddr, uint2 halfDims, uint2 fullDims,
                         int2 ipx, float4 depthRange, float depthFactor, float pxPerYd)
{
    static const float2 kDirs[8] = {
        float2( 0.707,  0.707), float2(-0.707,  0.707), float2( 0.707, -0.707), float2(-0.707, -0.707),
        float2( 1.0,  0.0), float2(-1.0,  0.0), float2( 0.0,  1.0), float2( 0.0, -1.0)
    };
    const float rMid = clamp(pxPerYd * 3.50, 24.0, 180.0);
    const float rFar = clamp(pxPerYd * 8.00, 56.0, 340.0);

    float maxD = 0.0;
    [unroll] for (uint k = 0; k < 8u; ++k) {
        const float rad = (k < 4u) ? rMid : rFar;
        const int2 nPx = clamp(ipx + int2(round(kDirs[k] * rad)), int2(0, 0), int2(fullDims) - 1);
        const float nW = depthTex.Load(int3(nPx, 0)).r;
        const float nS = LoadSeabedRaw(seabedAddr, halfDims, uint2(nPx));
        if (nW < nS - 1.0e-6 && nW < depthRange.y - 1.0e-5) {
            const float nZSeabed = RawToLinearZ(nS, depthRange);
            if (nZSeabed >= WATER_SKY_Z * 0.5) {
                maxD = max(maxD, 12.0);
            } else {
                const float nZWater = RawToLinearZ(nW, depthRange);
                const float nVDepth = max(nZSeabed - nZWater, 0.0) * depthFactor;
                maxD = max(maxD, nVDepth);
            }
        }
    }
    return maxD;
}

float3 EvalWaterLamps(float3 worldPos, float3 N, float3 V, float dist, float schlick,
                      float3 waterBody, float puddleFactor, uint lampCount)
{
    float3 sum = float3(0.0, 0.0, 0.0);
    const float rough = lerp(0.075, 0.16, smoothstep(10.0, 120.0, dist)) * lerp(1.0, 0.55, puddleFactor);
    const float a2 = rough * rough;
    const float specBase = 0.35 + 0.65 * schlick;
    const float3 diffTint = 0.45 + 0.55 * waterBody;
    const float diffScale = 0.24 * (1.0 - puddleFactor * 0.45);

    for (uint i = 0u; i < lampCount; ++i) {
        const uint base = WATER_PARAM_ROWS + i * 4u;
        const float4 r0 = WRow(base + 0u);
        const float4 r1 = WRow(base + 1u);
        const float4 r2 = WRow(base + 2u);
        const float4 r3 = WRow(base + 3u);

        const float3 toLight = r0.xyz - worldPos;
        const float d2 = dot(toLight, toLight);
        const float d = sqrt(max(d2, 1.0e-6));
        const float w = 1.0 - smoothstep(0.0, 1.0, saturate(d * r0.w - 3.0));
        if (w <= 0.001) {
            continue;
        }
        const float3 L = toLight / d;
        float cone = 1.0;
        if (r1.w > 0.0 || r3.w > 0.0) {
            const float cosAngle = dot(-L, r3.xyz);
            cone = smoothstep(r3.w, max(r1.w, r3.w + 1.0e-4), cosAngle);
            if (cone <= 0.001) {
                continue;
            }
        }
        const float atten = (w * cone) / max(r2.x + r2.y * d + r2.z * d2, 0.25);

        const float3 H = normalize(L - V);
        const float NdotH = saturate(dot(N, H));
        const float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
        const float ggx = min(a2 / (3.14159265 * denom * denom + 1.0e-5), 22.0);
        const float broad = pow(NdotH, 24.0) * 0.28;
        const float spec = (ggx * 0.14 + broad) * specBase * smoothstep(-0.15, 0.08, L.z);

        const float diff = saturate(dot(N, L) * 0.65 + 0.35) * diffScale;
        sum += r1.rgb * atten * (spec + diff * diffTint);
    }
    return sum / (1.0 + sum * 0.45);
}

// wxl.gxnative v4: evaluates shared per-frame point/spot lights directly from NativeFrame::lights BDA.
float3 EvalWaterSharedLamps(float3 worldPos, float3 N, float3 V, float dist, float schlick,
                            float3 waterBody, float puddleFactor, uint64_t lightsAddr, uint lightCount, uint strideBytes)
{
    float3 sum = float3(0.0, 0.0, 0.0);
    const float rough = lerp(0.075, 0.16, smoothstep(10.0, 120.0, dist)) * lerp(1.0, 0.55, puddleFactor);
    const float a2 = rough * rough;
    const float specBase = 0.35 + 0.65 * schlick;
    const float3 diffTint = 0.45 + 0.55 * waterBody;
    const float diffScale = 0.24 * (1.0 - puddleFactor * 0.45);
    const uint stride = max(strideBytes, NATIVE_LIGHT_STRIDE_BYTES);
    const uint count = min(lightCount, 64u);

    for (uint i = 0u; i < count; ++i) {
        float3 lightCol;
        float3 L;
        float atten;
        if (!EvalNativeLightTerms(lightsAddr + uint64_t(i) * uint64_t(stride), worldPos, lightCol, L, atten)) {
            continue;
        }
        const float3 H = normalize(L - V);
        const float NdotH = saturate(dot(N, H));
        const float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
        const float ggx = min(a2 / (3.14159265 * denom * denom + 1.0e-5), 22.0);
        const float broad = pow(NdotH, 24.0) * 0.28;
        const float spec = (ggx * 0.14 + broad) * specBase * smoothstep(-0.15, 0.08, L.z);

        const float diff = saturate(dot(N, L) * 0.65 + 0.35) * diffScale;
        sum += lightCol * atten * (spec + diff * diffTint);
    }
    return sum / (1.0 + sum * 0.45);
}

#endif
