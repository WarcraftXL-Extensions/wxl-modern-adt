// SPDX-License-Identifier: GPL-3.0-or-later
// The retail height fog as a native program of wxl.gxnative ("wxl-modern-adt/fog"): run by a renderer that draws the
// client's GX stream itself (wxl/abi/GxNative.h), over a full-screen triangle, at the client's second liquid pass (the
// opaque world drawn, nothing transparent yet), as the Direct3D 9 pass (shaders/RetailFog.hlsl) is. The same arithmetic:
// the fog itself is shaders/RetailFog.hlsli, included as it is (its record declared here, from the parameter block), the
// pixel's position from the world's depth line for line as RetailFog.hlsl; its CPU twin is fog/RetailFogPixel.hpp (Evaluate,
// Apply, the pixel's position).
//
// Compiled by DXC to SPIR-V (SM 6.6, Vulkan 1.3) by the extension's CMake into
// <build>/Extensions/wxl-modern-adt/shaders/fog.spv: a file beside the DLL, never inside it.
//
// What the renderer hands the program (its push constant, 64 bytes, abi 1 of WXL_GxNativeFrame::abi):
//   params      device address of the pass's parameter block (FogParams below)
//   depth       the window's depth (WXL_GX_NATIVE_READS_DEPTH): Direct3D's 0 near to 1 far, 1 where nothing was drawn; a
//               bindless image slot (bits 0-15) and a sampler slot (bits 16-31), 0xFFFFFFFF when the renderer could not
//               give it (then nothing is drawn)
// SV_Position is in pixels of the target. The output is blended over the target by its alpha (WXL_GX_NATIVE_BLEND):
// target * T + colour * (1 - T), the programs' own lerp(colour, surface, T); the target's alpha kept.
//
// FogParams (336 bytes, 21 rows of 4 floats, sent by fog/RetailFog.cpp; RetailFog.hlsl's c0-c20 in the same order):
//   rows 0-13   the fog record (RetailFogPixel.hpp FogRecord, as wxl.scene.fog publishes it), the light state's fog with the fog style applied
//   row 14      zMin, 1 / (zMax - zMin), projA, projB: the world's projection (SceneApi.h's terms)
//   row 15      xScale, yScale, 0, 0
//   row 16      u0, v0, 1 / (u1 - u0), 1 / (v1 - v0): the world's viewport in the target (v down)
//   rows 17-19  view space back to world axes
//   row 20      x: how much of the view's end colour covers the sky (0: the sky untouched); z, w: the sines it fades over

#define NO_SLOT 0xFFFFFFFFu
#define FOG_PARAM_ROWS 21

struct NativePush {
    uint64_t params;
    uint paramBytes;
    uint frame;
    float2 targetSize;
    uint scene;
    uint depth;
    uint inputs[8];
};

[[vk::push_constant]] NativePush g_push;
[[vk::binding(0, 0)]] Texture2D g_textures[];
[[vk::binding(1, 0)]] SamplerState g_samplers[];

#define RETAIL_FOG_RECORD_DECLARED
static float4 FogRecord[14];
#include "../RetailFog.hlsli"

float4 Row(uint i) { return vk::RawBufferLoad<float4>(g_push.params + 16u * i, 16); }

float4 PsMain(float4 position : SV_Position) : SV_Target {
    if (g_push.depth == NO_SLOT || g_push.params == 0 || g_push.paramBytes < FOG_PARAM_ROWS * 16) {
        discard;  // no depth or no parameters: the target is left as it is
    }
    [unroll] for (uint i = 0; i < 14; ++i) {
        FogRecord[i] = Row(i);
    }
    const float4 depthRange = Row(14);
    const float4 lens = Row(15);
    const float4 window = Row(16);
    const float3 toWorld0 = Row(17).xyz, toWorld1 = Row(18).xyz, toWorld2 = Row(19).xyz;
    const float4 sky = Row(20);

    // RetailFog.hlsl: uv at the pixel's centre (VPOS + 0.5 there; SV_Position is the centre here).
    const float2 uv = position.xy / g_push.targetSize;
    Texture2D depth = g_textures[NonUniformResourceIndex(g_push.depth & 0xFFFFu)];
    const float raw = depth.Load(int3(int2(position.xy), 0)).r;
    const float d = (raw - depthRange.x) * depthRange.y;
    const float2 w = (uv - window.xy) * window.zw;
    if (d >= 0.99999) {
        // The sky (the depth as it was cleared): untouched, unless the view's end is cut short (RetailFog.hlsl).
        const float3 ray = float3((w.x * 2.0 - 1.0) / lens.x, (1.0 - w.y * 2.0) / lens.y, 1.0);
        const float3 dir = ray.x * toWorld0 + ray.y * toWorld1 + ray.z * toWorld2;
        const float up = dir.z / max(length(dir), 1.0e-6);
        const float cover = sky.x * (1.0 - smoothstep(sky.z, sky.w, up));
        if (cover - 1.0e-4 < 0.0) {
            discard;
        }
        return float4(FogRecord[1].yzw * FogRecord[12].w, cover);
    }
    // SceneApi.h: viewZ = projA / (d - projB); x and y from the viewport's 0..1 coordinates, v down.
    const float z = depthRange.z / (d - depthRange.w);
    const float3 view = float3((w.x * 2.0 - 1.0) * z / lens.x, (1.0 - w.y * 2.0) * z / lens.y, z);
    const float3 rel = view.x * toWorld0 + view.y * toWorld1 + view.z * toWorld2;
    float t;
    float3 colour;
    RetailFog(rel, t, colour);
    // A depth or a row gone wrong (NaN or inf) leaves the scene as it is, never all fog (RetailFog.hlsl).
    const bool sane = t >= 0.0 && t <= 1.0 && z > 0.0 && z < 1.0e7 && dot(colour, colour) >= 0.0 && dot(colour, colour) < 1.0e6;
    t = sane ? t : 1.0;
    colour = sane ? colour : float3(0.0, 0.0, 0.0);
    return float4(colour * FogRecord[12].w, 1.0 - t);
}
