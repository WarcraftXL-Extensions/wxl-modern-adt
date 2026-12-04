// SPDX-License-Identifier: GPL-3.0-or-later
// Native retail water passes (wxl.gxnative v3): shared push constants, frame block helpers, seabed depth packing,
// and parameter block layout shared between C++ (src/water/NativeWater.hpp) and HLSL.
//
// Three passes per frame when water is visible (zero cost when no water draws):
//   1. water_noise (compute, once per session): builds a tileable 512x512 RGBA16F wave normal/height/foam atlas
//      (volume 10: RG wave gradient dh/du, dh/dv; B wave height 0..1; A organic shoreline foam lace 0..1).
//   2. water_depth (compute, at OnLiquidRender pass 1 before Liquid::CRenderer::Flush): copies the pre-water
//      hardware depth buffer 1:1 into volume 11 (ceil(W/2) x ceil(H/2) x 4 R32F, supporting up to 4094x4094).
//   3. water_shade (pixel, immediately after Liquid::CRenderer::Flush pass 1, where water meshes wrote depth
//      with ColorWrite=0): detects water pixels by exact depth difference (rawWater < rawSeabed), reconstructs
//      world surface and seabed positions from NativeFrame, and renders retail-grade refracted, reflected,
//      foamed, height-fogged water over the untouched pre-water scene colour.

#ifndef WXL_MODERN_ADT_NATIVE_WATER_HLSLI
#define WXL_MODERN_ADT_NATIVE_WATER_HLSLI

#include "native_frame.hlsli"

#define NO_SLOT RENDER_NATIVE_NO_SLOT
#define WATER_NOISE_SIZE 512u
#define WATER_PARAM_ROWS 42u

// NativeFrame v3/v4 rows (immediately after WATER_PARAM_ROWS, aligned to 16 bytes).
#define NF_VIEW         RENDER_NATIVE_FRAME_VIEW
#define NF_PROJ         RENDER_NATIVE_FRAME_PROJECTION
#define NF_VIEW_PROJ    RENDER_NATIVE_FRAME_VIEW_PROJECTION
#define NF_INV_VP       RENDER_NATIVE_FRAME_INVERSE_VIEW_PROJECTION
#define NF_VIEWPORT     RENDER_NATIVE_FRAME_VIEWPORT
#define NF_DEPTH_RANGE  RENDER_NATIVE_FRAME_DEPTH_RANGE
#define NF_CAMERA       RENDER_NATIVE_FRAME_CAMERA
#define NF_WINDOW       RENDER_NATIVE_FRAME_WINDOW
#define NF_TIME         RENDER_NATIVE_FRAME_TIME
#define NF_STATE        RENDER_NATIVE_FRAME_STATE
#define NF_SUN_DIR      RENDER_NATIVE_FRAME_SUN_DIR
#define NF_LIGHTS_ROW   RENDER_NATIVE_FRAME_LIGHTS_ROW

#define NF_FLAG_WORLD   RENDER_NATIVE_FRAME_WORLD
#define NF_FLAG_ENV     RENDER_NATIVE_FRAME_ENV
#define NF_FLAG_LIGHTS  RENDER_NATIVE_FRAME_LIGHTS
#define WATER_SKY_Z     1.0e8

struct NativePush {
    uint64_t params;
    uint paramBytes;
    uint frame;
    float2 targetSize;
    uint scene;
    uint depth;
    uint inputs[8];
    uint64_t buffers[6];
    uint groupsX;
    uint groupsY;
    uint groupsZ;
    uint fresh;
};

[[vk::push_constant]] NativePush g_push;
[[vk::binding(0, 0)]] Texture2D g_textures[];
[[vk::binding(1, 0)]] SamplerState g_samplers[];

float4 WRow(uint i) { return vk::RawBufferLoad<float4>(g_push.params + 16u * i, 16); }

uint64_t FrameBlockBase()
{
    const uint offset = ((g_push.paramBytes + 15u) / 16u) * 16u;
    return g_push.params + uint64_t(offset);
}

float4 FrameRow(uint i) { return vk::RawBufferLoad<float4>(FrameBlockBase() + 16u * i, 16); }
uint4 FrameWords(uint i) { return vk::RawBufferLoad<uint4>(FrameBlockBase() + 16u * i, 16); }

uint2 PackHalf4(float4 v)
{
    return uint2(f32tof16(v.x) | (f32tof16(v.y) << 16), f32tof16(v.z) | (f32tof16(v.w) << 16));
}

void StoreHalf4(uint64_t at, uint2 size, uint2 c, float4 v)
{
    vk::RawBufferStore<uint2>(at + 8u * uint64_t(c.x + size.x * c.y), PackHalf4(v), 8);
}

// 1:1 pixel depth storage packed into (halfW x halfH x 4) R32F to stay within the 2047 volume dimension limit up to 4094x4094.
uint64_t SeabedOffset(uint2 halfDims, uint2 px)
{
    const uint2 cell = px >> 1u;
    const uint slice = (px.x & 1u) | ((px.y & 1u) << 1u);
    const uint64_t stride = uint64_t(halfDims.x) * uint64_t(halfDims.y);
    return 4u * (uint64_t(cell.x) + uint64_t(halfDims.x) * uint64_t(cell.y) + stride * uint64_t(slice));
}

void StoreSeabedRaw(uint64_t at, uint2 halfDims, uint2 px, float rawDepth)
{
    vk::RawBufferStore<float>(at + SeabedOffset(halfDims, px), rawDepth, 4);
}

float LoadSeabedRaw(uint64_t at, uint2 halfDims, uint2 px)
{
    return vk::RawBufferLoad<float>(at + SeabedOffset(halfDims, px), 4);
}

#endif
