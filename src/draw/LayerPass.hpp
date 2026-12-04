// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain drawing features: layers 4 to 7 over the client's four, texture scale, upside-down ground.

#pragma once

#include "bind/LayerSide.hpp"
#include "draw/ExtraAlpha.hpp"
#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::draw
{
    /// What the drawing natives do beyond the client (each off: the client's own look).
    struct DrawSettings
    {
        bool layerPass = false;
        bool textureScale = false;
        bool upsideDown = false;
    };
    inline DrawSettings g_draw{};

    /// The upside-down map flag (MPHD 0x20): its ground faces down, a ceiling.
    inline constexpr uint32_t kUpsideDown = 0x20;

    /// The texture coordinates' factor of a layer (1 / 2^scale of its texture's flags), 1 when texture scale is off.
    float LayerScale(const client::CMapRenderChunk* renderChunk, uint32_t textureId);

    /// A chunk's alpha sources as the client reads them: MCAL bounded by its MCNK, the shadow, the form, the side.
    bool ChunkAlphaOf(const client::CMapChunk* chunk, ChunkAlpha& out);

    /// The extra layers of a render chunk the pass draws (the first map chunk's, up to four), or 0.
    uint32_t PassLayers(const client::CMapRenderChunk* renderChunk, LayerAlpha* layers, const client::SMLayer** entries);

    /// After the client makes a render chunk's alpha texture: the pass textures of its extra layers.
    void AllocPassTextures(client::CMapRenderChunk* renderChunk);

    /// The pass textures of a slot, closed (the slot goes or is begun again).
    void ReleasePassTextures(bind::ExtraLayers& slot);

    /// The client's alpha texture of a render chunk with extra layers, its alphas rescaled (big alpha).
    void RescaleFirstPass(client::CMapRenderChunk* renderChunk, uint32_t* texels, int32_t pitch);

    /// How the client draws a render chunk's layers: through the terrain vertex program, or the fixed vertex path
    /// with texture transforms.
    enum class Path : uint8_t
    {
        VertexProgram,
        FixedVertex,
    };

    /// A layer's texture animation (flags 0x40: direction flags & 7, speed (flags >> 3) & 7), in texture units.
    client::C4Vector Animation(uint32_t flags);

    /// Layers 4 to 7 of a render chunk laid over what the client drew, one draw each, then every state put back.
    void DrawExtraLayers(client::CMapRenderChunk* renderChunk, Path path);

    /// The texture of a pass texture's latch (the client's texture callback form).
    void __cdecl PassTextureLatch(int32_t command, uint32_t width, uint32_t height, uint32_t depth, uint32_t mip, void* user,
                                  uint32_t& stride, const void*& texels);

    /// The pass's counters: textures and GPU bytes alive (and the peak), chunks and draws made, layers cut.
    struct PassCounters
    {
        uint64_t textures = 0, bytes = 0, peakBytes = 0;
        uint64_t chunksDrawn = 0, draws = 0, cut = 0, skippedPairs = 0;
    };
    PassCounters PassNow();
    void PassDrawn(uint32_t draws);
    void ResetPassCounters();
}
