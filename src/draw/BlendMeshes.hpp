// SPDX-License-Identifier: GPL-3.0-or-later
// Blend meshes (MBMH, MBNV, MBMI, each chunk's MCBB): the base of a placed map object faded into the terrain,
// drawn with the chunks that list them. A reconstruction: no newer client's program for them could be read.

#pragma once

#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::draw
{
    /// The blend meshes' settings (live: the module follows their changes).
    struct BlendSettings
    {
        bool on = false;
        bool vertexColor = true;   ///< the mesh's first colour shades it (else the terrain's neutral 0.5)
    };
    inline BlendSettings g_blend{};

    /// After a render chunk's terrain is drawn (vertex program path): the blend batches of its map chunks, each with
    /// its placed map object's material faded into the terrain under it; every state put back.
    void DrawBlendMeshes(client::CMapRenderChunk* renderChunk);

    /// What the blend meshes met: batches drawn, and those left out by reason (each reason logged once).
    struct BlendCounters
    {
        uint64_t drawn = 0, notPlaced = 0, notLoaded = 0, noMaterial = 0, badRange = 0, noProgram = 0;
    };
    BlendCounters BlendNow();
    void ResetBlendCounters();

    /// The vertex rows the blend mesh's vertex program reads beyond the terrain's: the placement matrix (4 rows), the
    /// shading switch, the alpha texture's coordinates (scale, offset).
    inline constexpr uint32_t kBlendPlacementRow = 49, kBlendShadeRow = 53, kBlendAlphaScaleRow = 54, kBlendAlphaOffsetRow = 55;

    /// A blend mesh pixel program's index: (layers - 1) + 4 big + 8 cube-mapped layer 0 + 16 height blend.
    constexpr uint32_t BlendProgramIndex(uint32_t layers, bool big, bool env, bool height)
    {
        return (layers - 1) + (big ? 4u : 0u) + (env ? 8u : 0u) + (height ? 16u : 0u);
    }
}
