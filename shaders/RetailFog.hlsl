// SPDX-License-Identifier: GPL-3.0-or-later
// The retail height fog laid over the opaque world, one full-screen pass (src/fog/FogDevice.cpp), before the transparent
// things are drawn: each pixel's position from wxl.scene's depth (INTZ), the newer client's fog at it (RetailFog.hlsli),
// written as (fog colour, 1 - T) and blended SRCALPHA / INVSRCALPHA: scene * T + colour * (1 - T), the programs' own
// lerp(colour, surface, T). The sky (the cleared depth) is left alone. Compiled to vs_3_0 and ps_3_0.
//
// Pixel rows: c0-c13 the fog record; c14 (zMin, 1 / (zMax - zMin), projA, projB) and c15 (xScale, yScale, 1 / width,
// 1 / height) the scene's projection and size (SceneApi.h); c16 the world's viewport in the texture (u0, v0, 1 / (u1 - u0),
// 1 / (v1 - v0)); c17-c19 the rows that take a view-space position back to world axes. Sampler 0: the depth, point.

#if VERTEX

struct VsIn
{
    float2 position : POSITION;
};

float4 main(VsIn i) : POSITION
{
    return float4(i.position, 0.0, 1.0);
}

#else

#include "RetailFog.hlsli"

float4 DepthRange : register(c14);
float4 Lens : register(c15);
float4 Window : register(c16);
float4 ToWorld[3] : register(c17);
// x: how much of the view's end colour covers the sky (the cleared depth) when RetailViewDistance cuts the client's far clip
// (wxl.scene.fog viewCut), 0: the sky untouched; y: the count's mode (1 only the pixels covered at full opacity kept, 2 only
// the sky's); z, w: the sines of the elevations the cover fades over, full below z, none above w (an open map: the cut opens
// near the horizon, the sky above stays the sky; a closed one: 2, 3, past every sine: every angle covered).
float4 Sky : register(c20);

sampler2D Depth : register(s0);

float4 main(float2 vpos : VPOS) : COLOR0
{
    float2 uv = (vpos + 0.5) * Lens.zw;
    float raw = tex2D(Depth, uv).r;
    float d = (raw - DepthRange.x) * DepthRange.y;
    // The sky: the depth buffer as it was cleared (SceneApi.h: raw at or past the far end of the range). Untouched, unless the
    // view's end is cut short: then what the cut opens (the client's sky dome, its stars) is the view's end colour.
    clip(Sky.x > 0.0 || Sky.y > 1.5 ? 1.0 : 0.99999 - d);
    float2 w = (uv - Window.xy) * Window.zw;
    if (d >= 0.99999)
    {
        float3 ray = float3((w.x * 2.0 - 1.0) / Lens.x, (1.0 - w.y * 2.0) / Lens.y, 1.0);
        float3 dir = ray.x * ToWorld[0].xyz + ray.y * ToWorld[1].xyz + ray.z * ToWorld[2].xyz;
        float up = dir.z / max(length(dir), 1.0e-6);
        float cover = Sky.x * (1.0 - smoothstep(Sky.z, Sky.w, up));
        clip(Sky.y > 1.5 ? 1.0 : Sky.y > 0.5 ? cover - 0.99 : cover - 1.0e-4);
        return float4(FogRecord[1].yzw * FogRecord[12].w, cover);
    }
    // SceneApi.h: viewZ = projA / (d - projB); x and y from the viewport's 0..1 coordinates, v down.
    float z = DepthRange.z / (d - DepthRange.w);
    float3 view = float3((w.x * 2.0 - 1.0) * z / Lens.x, (1.0 - w.y * 2.0) * z / Lens.y, z);
    float3 rel = view.x * ToWorld[0].xyz + view.y * ToWorld[1].xyz + view.z * ToWorld[2].xyz;
    float t;
    float3 colour;
    RetailFog(rel, t, colour);
    // A depth or a row gone wrong (NaN or inf: a comparison with them is false) leaves the scene as it is, never all fog
    // (saturate(NaN) is 0 on most hardware: the whole screen the fog's colour).
    bool sane = t >= 0.0 && t <= 1.0 && z > 0.0 && z < 1.0e7 && dot(colour, colour) >= 0.0 && dot(colour, colour) < 1.0e6;
    t = sane ? t : 1.0;
    colour = sane ? colour : float3(0.0, 0.0, 0.0);
    clip(Sky.y > 1.5 ? -1.0 : Sky.y > 0.5 ? 0.01 - t : 1.0);
    return float4(colour * FogRecord[12].w, 1.0 - t);
}

#endif
