// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fog's noise (shaders/native/volumetric.hlsli): a 64^3 volume that tiles, made once, the first frame its
// volume is new (NativePush::fresh bit 0; the other frames the pass returns at once). Channels, each 0..1:
//   r  gradient noise, three octaves (periods of 4, 8 and 16 cells over the volume)
//   g  Worley noise inverted (1 at a cell's point), 8 cells
//   b  Worley noise inverted, 16 cells
//   a  Worley noise inverted, 32 cells
// The fog's shapes (vfog_inject) are the gradient noise eroded by the Worley ones: billows, then wisps. The usual cloud
// noise of real-time volumetrics; its mixes and periods here are chosen values.
//
// Input 0: volume 1, RGBA8 64 x 64 x 64, by address. Groups: 16 x 16 x 16 of 4 x 4 x 4.

#include "volumetric.hlsli"

#define SIZE 64u

uint Hash(uint3 p)
{
    uint h = p.x * 0x8DA6B343u ^ p.y * 0xD8163841u ^ p.z * 0xCB1AB31Fu;
    h ^= h >> 13;
    h *= 0x85EBCA6Bu;
    h ^= h >> 16;
    return h;
}

float3 Gradient(uint3 cell)
{
    const uint h = Hash(cell);
    const float3 g = float3(h & 0x3FFu, (h >> 10) & 0x3FFu, (h >> 20) & 0x3FFu) / 511.5 - 1.0;
    return normalize(g + 1.0e-4);
}

/// Gradient noise of `period` cells over the volume, at the volume's point u (0..1), about -1..1.
float Perlin(float3 u, uint period)
{
    const float3 p = u * period;
    const float3 i = floor(p);
    const float3 f = p - i;
    const float3 s = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float n[8];
    [unroll] for (uint k = 0; k < 8; ++k) {
        const uint3 o = uint3(k & 1u, (k >> 1) & 1u, (k >> 2) & 1u);
        const uint3 c = (uint3(i) + o) % period;
        n[k] = dot(Gradient(c), f - float3(o));
    }
    const float x00 = lerp(n[0], n[1], s.x), x10 = lerp(n[2], n[3], s.x);
    const float x01 = lerp(n[4], n[5], s.x), x11 = lerp(n[6], n[7], s.x);
    return lerp(lerp(x00, x10, s.y), lerp(x01, x11, s.y), s.z) * 1.6;
}

/// Worley noise inverted (1 at a cell's point, 0 a cell away) of `period` cells.
float Worley(float3 u, uint period)
{
    const float3 p = u * period;
    const float3 i = floor(p);
    float best = 1.0e9;
    [unroll] for (int z = -1; z <= 1; ++z) {
        [unroll] for (int y = -1; y <= 1; ++y) {
            [unroll] for (int x = -1; x <= 1; ++x) {
                const float3 c = i + float3(x, y, z);
                const uint3 wrapped = uint3((int3(c) % (int)period + (int)period) % (int)period);
                const uint h = Hash(wrapped + 7919u);
                const float3 at = c + float3(h & 0x3FFu, (h >> 10) & 0x3FFu, (h >> 20) & 0x3FFu) / 1023.0;
                const float3 d = at - p;
                best = min(best, dot(d, d));
            }
        }
    }
    return saturate(1.0 - sqrt(best));
}

[numthreads(4, 4, 4)]
void CsMain(uint3 id : SV_DispatchThreadID)
{
    if ((g_push.fresh & 1u) == 0 || g_push.buffers[0] == 0 || any(id >= SIZE)) {
        return;
    }
    const float3 u = (float3(id) + 0.5) / SIZE;
    const float perlin = Perlin(u, 4) * 0.6 + Perlin(u, 8) * 0.3 + Perlin(u, 16) * 0.1;
    const float4 v = saturate(float4(perlin * 0.5 + 0.5, Worley(u, 8), Worley(u, 16), Worley(u, 32)));
    const uint4 b = uint4(round(v * 255.0));
    vk::RawBufferStore<uint>(g_push.buffers[0] + 4u * (id.x + SIZE * (id.y + SIZE * id.z)), b.x | (b.y << 8) | (b.z << 16) | (b.w << 24), 4);
}
