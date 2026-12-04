// SPDX-License-Identifier: GPL-3.0-or-later
// Tileable 512x512 RGBA16F wave normal, height, and shoreline foam lace atlas (volume 10).
// Runs once when volume 10 is created (NativePush::fresh & 1), generating exact periodic wave derivatives
// (zero seams at wrap boundaries, zero BC5 block artifacts) and cellular/Perlin foam lace.

#include "water.hlsli"

static const float kTau = 6.28318530718;

float Hash21(float2 p, float period)
{
    p = fmod(fmod(p, period) + period, period);
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

float2 Hash22(float2 p, float period)
{
    p = fmod(fmod(p, period) + period, period);
    float3 p3 = frac(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.xx + p3.yz) * p3.zy);
}

// Smooth periodic value noise returning (value, d/du, d/dv) on [0, 1]^2 with integer frequency `period`.
float3 PeriodicNoiseDeriv(float2 uv, float period)
{
    const float2 p = uv * period;
    const float2 i = floor(p);
    const float2 f = p - i;
    const float2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    const float2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);

    const float a = Hash21(i + float2(0.0, 0.0), period);
    const float b = Hash21(i + float2(1.0, 0.0), period);
    const float c = Hash21(i + float2(0.0, 1.0), period);
    const float d = Hash21(i + float2(1.0, 1.0), period);

    const float k0 = a;
    const float k1 = b - a;
    const float k2 = c - a;
    const float k3 = a - b - c + d;

    const float val = k0 + k1 * u.x + k2 * u.y + k3 * u.x * u.y;
    const float2 grad = (float2(k1 + k3 * u.y, k2 + k3 * u.x) * du) * period;
    return float3(val, grad.x, grad.y);
}

// Periodic Worley cellular distance (F1, F2 - F1) for crisp organic shoreline foam webbing.
float2 PeriodicWorley(float2 uv, float period)
{
    const float2 p = uv * period;
    const float2 i = floor(p);
    const float2 f = p - i;
    float f1 = 8.0;
    float f2 = 8.0;
    [unroll] for (int dy = -1; dy <= 1; ++dy) {
        [unroll] for (int dx = -1; dx <= 1; ++dx) {
            const float2 cell = float2(dx, dy);
            const float2 rnd = Hash22(i + cell, period);
            const float2 diff = cell + rnd - f;
            const float d = dot(diff, diff);
            if (d < f1) {
                f2 = f1;
                f1 = d;
            } else if (d < f2) {
                f2 = d;
            }
        }
    }
    return float2(sqrt(f1), sqrt(f2) - sqrt(f1));
}

// Multi-directional periodic trochoidal wave sum returning (height, dh/du, dh/dv).
float3 WaveField(float2 uv)
{
    // 10 integer wave vectors so every wave wraps with C-infinity continuity across [0, 1]^2.
    static const float4 kWaves[10] = {
        float4( 1.0,  2.0, 0.220, 0.40),
        float4(-2.0,  1.0, 0.190, 1.70),
        float4( 3.0, -1.0, 0.145, 2.90),
        float4( 2.0,  3.0, 0.130, 0.85),
        float4(-3.0, -2.0, 0.115, 4.10),
        float4( 5.0,  2.0, 0.085, 5.20),
        float4(-4.0,  5.0, 0.075, 2.15),
        float4( 7.0, -3.0, 0.055, 3.60),
        float4(-6.0, -5.0, 0.048, 1.05),
        float4( 9.0,  6.0, 0.036, 4.85),
    };

    float h = 0.0;
    float2 grad = float2(0.0, 0.0);
    [unroll] for (uint k = 0; k < 10; ++k) {
        const float2 w = kWaves[k].xy;
        const float amp = kWaves[k].z;
        const float phase = kTau * dot(w, uv) + kWaves[k].w;
        const float s = sin(phase);
        const float c = cos(phase);
        // Mild sharpening (trochoidal crests, rounded troughs) matching natural water waves.
        const float shaped = 0.5 + 0.5 * s;
        const float crest = pow(max(shaped, 1.0e-4), 1.35);
        const float dCrest = 1.35 * pow(max(shaped, 1.0e-4), 0.35) * 0.5 * c;
        h += amp * (crest - 0.5);
        grad += (amp * dCrest * kTau) * w;
    }

    // Domain-warped organic chop + capillary ripples (periodic frequencies 8, 16, 32, 64).
    const float3 n1 = PeriodicNoiseDeriv(uv, 8.0);
    const float3 n2 = PeriodicNoiseDeriv(uv + float2(0.37, 0.61), 16.0);
    const float3 n3 = PeriodicNoiseDeriv(uv + float2(0.19, 0.83), 32.0);
    const float3 n4 = PeriodicNoiseDeriv(uv + float2(0.73, 0.29), 64.0);

    h += 0.14 * (n1.x - 0.5) + 0.09 * (n2.x - 0.5) + 0.05 * (n3.x - 0.5) + 0.025 * (n4.x - 0.5);
    grad += 0.14 * n1.yz + 0.09 * n2.yz + 0.05 * n3.yz + 0.025 * n4.yz;

    // Normalize gradient into a clean retail normal-map scale (~[-1, 1]).
    return float3(saturate(0.5 + h * 0.72), grad * 0.048);
}

[numthreads(8, 8, 1)]
void CsMain(uint3 tid : SV_DispatchThreadID)
{
    if (g_push.buffers[0] == 0) {
        return;
    }
    if ((g_push.fresh & 1u) == 0u) {
        return;
    }
    if (tid.x >= WATER_NOISE_SIZE || tid.y >= WATER_NOISE_SIZE) {
        return;
    }

    const float2 uv = (float2(tid.xy) + 0.5) / float(WATER_NOISE_SIZE);
    const float3 wave = WaveField(uv);

    // Soft painterly retail sea-foam froth (no Voronoi spiderweb grid):
    // domain-warped multi-octave FBM froth clouds with subtle micro-bubble stipple.
    const float3 warpA = PeriodicNoiseDeriv(uv + float2(0.11, 0.43), 6.0);
    const float3 warpB = PeriodicNoiseDeriv(uv + float2(0.59, 0.21), 12.0);
    const float2 foamUv = uv + float2(warpA.x - 0.5, warpB.x - 0.5) * 0.095;

    const float f1 = PeriodicNoiseDeriv(foamUv, 6.0).x;
    const float f2 = PeriodicNoiseDeriv(foamUv + float2(0.31, 0.73), 12.0).x;
    const float f3 = PeriodicNoiseDeriv(foamUv + float2(0.67, 0.19), 24.0).x;
    const float f4 = PeriodicNoiseDeriv(foamUv + float2(0.17, 0.53), 48.0).x;
    const float f5 = PeriodicNoiseDeriv(foamUv + float2(0.83, 0.41), 96.0).x;

    // Soft puffy white-water cloud density with delicate fine bubble stippling.
    const float fbm = f1 * 0.34 + f2 * 0.28 + f3 * 0.20 + f4 * 0.12 + f5 * 0.06;
    const float2 bubbleCell = PeriodicWorley(foamUv + float2(0.13, 0.39), 28.0);
    const float microPores = smoothstep(0.10, 0.42, bubbleCell.x); // soft rounded pinholes, never sharp net lines
    const float foam = saturate(smoothstep(0.24, 0.78, fbm) * (0.72 + 0.28 * microPores));

    // Store (dh/du, dh/dv, height, foam) in RGBA16F.
    StoreHalf4(g_push.buffers[0], uint2(WATER_NOISE_SIZE, WATER_NOISE_SIZE), tid.xy, float4(wave.y, wave.z, wave.x, foam));
}
