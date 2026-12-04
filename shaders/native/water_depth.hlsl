// SPDX-License-Identifier: GPL-3.0-or-later
// Captures the pre-water hardware depth buffer 1:1 into volume 11 (ceil(W/2) x ceil(H/2) x 4 R32F)
// right before Liquid::CRenderer::Flush(pass 1). Water meshes then write exact water surface depth
// with ColorWrite=0, and water_shade compares post-water depth against this pre-water seabed depth.

#include "water.hlsli"

[numthreads(8, 8, 1)]
void CsMain(uint3 tid : SV_DispatchThreadID)
{
    if (g_push.depth == NO_SLOT || g_push.buffers[0] == 0) {
        return;
    }
    const uint2 fullSize = uint2(g_push.targetSize + 0.5);
    if (tid.x >= fullSize.x || tid.y >= fullSize.y) {
        return;
    }
    const uint2 halfDims = (fullSize + 1u) >> 1u;
    Texture2D depthTex = g_textures[NonUniformResourceIndex(g_push.depth & 0xFFFFu)];
    const float raw = depthTex.Load(int3(int2(tid.xy), 0)).r;
    StoreSeabedRaw(g_push.buffers[0], halfDims, tid.xy, raw);
}
