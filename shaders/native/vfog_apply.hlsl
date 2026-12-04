// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fog over the scene (shaders/native/volumetric.hlsli): at each pixel, the integrated volume at the world's
// depth there (the sky: the far end of the froxels), read linearly; scene * T + S, as a blend of alpha 1 - T. The veil after
// a jump out of the wall (fog/FogWall.cpp) on top: the fog's colour over everything by its share.
//
// Input 0: the integrated volume (volume 4, by address, read filtered: LoadVolume); the window's depth
// (WXL_GX_NATIVE_READS_DEPTH). Blended over the back buffer by its alpha (WXL_GX_NATIVE_BLEND).

#include "volumetric.hlsli"

float4 PsMain(float4 position : SV_Position) : SV_Target
{
    if (!ParamsHold(VFOG_ROWS) || g_push.depth == NO_SLOT || g_push.buffers[0] == 0) {
        discard;
    }
    const float4 depthRange = Row(14);
    const float4 lens = Row(15);
    const float4 window = Row(16);
    const float4 grid = Row(21);
    const float4 slices = Row(22);
    const float4 veilRow = Row(33);
    const float2 uv = position.xy / g_push.targetSize;
    const float2 w = (uv - window.xy) * window.zw;
    if (any(w < 0.0) || any(w > 1.0)) {
        discard;
    }
    Texture2D depth = g_textures[NonUniformResourceIndex(g_push.depth & 0xFFFFu)];
    const float raw = depth.Load(int3(int2(position.xy), 0)).r;
    const float d = (raw - depthRange.x) * depthRange.y;
    const float z = d < 0.99999 ? depthRange.z / (d - depthRange.w) : slices.y;
    const float s = SliceOf(clamp(z, slices.x, slices.y), slices, grid.z);
    const float4 fog = LoadVolume(g_push.buffers[0], uint3(grid.xyz), float3(w, (s - 0.5) / grid.z));
    float3 gathered = max(fog.rgb, 0.0);
    float left = saturate(fog.a);
    // The debug view (1): the cover in magenta.
    if (veilRow.y > 0.5 && veilRow.y < 1.5) {
        return float4(1.0, 0.0, 1.0, (1.0 - left) > 1.0e-3 ? 1.0 : 0.0);
    }
    const float v = saturate(veilRow.x);
    if (v > 0.0) {
        LoadRecord();
        float3 colour = Row(28).rgb;
        if (Row(28).w > 0.5) {
            float t;
            const float3 ray = ViewRay(w, lens);
            const float3 dir = ray.x * Row(17).xyz + ray.y * Row(18).xyz + ray.z * Row(19).xyz;
            RetailFog(normalize(dir) * 200.0, t, colour);
            colour *= FogRecord[12].w;
        }
        gathered = gathered * (1.0 - v) + colour * v;
        left *= 1.0 - v;
    }
    const float alpha = 1.0 - left;
    if (alpha < 1.0e-4) {
        discard;
    }
    const float3 colour = gathered / alpha;
    const bool sane = all(colour == colour) && dot(colour, colour) < 1.0e6;
    return sane ? float4(colour, alpha) : float4(0.0, 0.0, 0.0, 0.0);
}
