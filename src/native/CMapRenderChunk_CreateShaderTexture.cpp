// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::CreateShaderTexture replaced whole: a render chunk's alpha (and shadow) texels written into the
// client's shared texel buffer by the client's own unpacker, from the MCAL alphas and MCSH shadow of its map chunk, then
// of a big-alpha pair's second chunk. At most the client's four layers are handed over; a split tile's layer count is
// its _tex0's (bind::LayerCount), the alpha scale is bind::MampValue's, and with the layer pass on the first pass's
// alphas are rescaled under the layers drawn over them (draw::RescaleFirstPass).

#include "bind/ChunkLayers.hpp"
#include "bind/LayerSide.hpp"
#include "draw/LayerPass.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorld.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        // The client's unpacker (thiscall, callee pops): the texels, the destination offset and pitch (in texels), the
        // side, the four cursors, the starting slot, the shadow map, the texel format, the MCNK's 0x8000 flag.
        inline const auto UnpackAlphaShadowBits =
            reinterpret_cast<void(__fastcall*)(CMapRenderChunk*, void*, void*, int32_t, int32_t, uint32_t, CMapRenderChunk_SLayerAlpha*,
                                               int32_t, uint8_t*, int32_t, int32_t)>(off::CMapRenderChunk::UnpackAlphaShadowBits);

        constexpr uint32_t kBigAlpha = 0x4;              // SMMapHeader::m_flags
        constexpr uint32_t kEnableShadow = 0x40;         // CWorld::enables (Enable_Shadow)
        constexpr uint32_t kHasShadow = 0x1;             // SMChunk::m_flags: MCSH present
        constexpr uint32_t kDoNotFixAlpha = 0x8000;      // SMChunk::m_flags: handed to the unpacker as is
        constexpr uint32_t kAlphaMap = 0x100;            // SMLayer::m_flags: the layer has an alpha map in MCAL
        constexpr uint8_t kPairAbove = 0x1;              // m_unkFlags: the second chunk below the first
        constexpr uint8_t kPairBeside = 0x2;             // m_unkFlags: the second chunk beside the first
        constexpr int16_t kReduced = 0x8;                // m_renderFlags: the texture at half its side
        constexpr int32_t kFormat4444 = 3;
        constexpr int32_t kFormat8888 = 2;
        constexpr uint32_t kCursors = bind::kClientLayers;

        /// A cursor aimed at a layer: its flags, and its alphas when it has an alpha map (else left as it was).
        void Aim(CMapRenderChunk_SLayerAlpha& cursor, const CMapChunk* chunk, const SMLayer& layer)
        {
            cursor.m_flags = layer.m_flags;
            if (layer.m_flags & kAlphaMap)
                cursor.m_alphaData = chunk->m_additionalShadowmap + layer.m_offsetInMCAL;
        }

        /// A chunk's shadow map when it has one and shadows are on, else null.
        uint8_t* ShadowOf(const CMapChunk* chunk, bool shadows)
        {
            return shadows && (chunk->m_header->m_flags & kHasShadow) ? chunk->m_shadowMap : nullptr;
        }
    }

    void __fastcall CMapRenderChunk_CreateShaderTexture(CMapRenderChunk* self, void* /*edx*/)
    {
        const auto* mapHeader = reinterpret_cast<const SMMapHeader*>(off::CMap::header);
        const bool bigAlpha = (mapHeader->m_flags & kBigAlpha) != 0;
        const bool shadows = (*reinterpret_cast<const uint32_t*>(off::CWorld::enables) & kEnableShadow) != 0;
        void* const texels = reinterpret_cast<void*>(off::CMapRenderChunk::s_defaultTex);
        const int32_t format = bigAlpha ? kFormat8888 : kFormat4444;
        const bool reduced = (self->m_renderFlags & kReduced) != 0;

        const CMapChunk* first = self->m_mapChunks[0];
        // The side: 64 shifted by the alpha scale, the shift's count kept to its 5 low bits (7 to 31 give 0).
        const int32_t side = 64 >> (bind::MampValue(first) & 31);
        int32_t pitch = side;
        if (self->m_unkFlags & kPairBeside)
            pitch *= 2;
        if (reduced)
            pitch >>= 1;

        CMapRenderChunk_SLayerAlpha cursors[kCursors] = {};
        const uint32_t firstCount = bind::LayerCount(first);
        for (uint32_t k = 0; k < firstCount && k < kCursors; ++k)
            Aim(cursors[k], first, first->m_layers[k]);
        UnpackAlphaShadowBits(self, nullptr, texels, 0, pitch, static_cast<uint32_t>(side), cursors, 0, ShadowOf(first, shadows),
                              format, static_cast<int32_t>(first->m_header->m_flags & kDoNotFixAlpha));
        draw::RescaleFirstPass(self, static_cast<uint32_t*>(texels), pitch);

        const CMapChunk* second = self->m_mapChunks[1];
        if (!second)
            return;

        // The second chunk's layers go to the slot of the render chunk's layer of the same texture; the flags of the
        // first chunk stay where none is found.
        for (CMapRenderChunk_SLayerAlpha& cursor : cursors)
            cursor.m_alphaData = nullptr;
        const uint32_t slots = self->m_layersCount < kCursors ? self->m_layersCount : kCursors;
        int32_t start = 0;
        const uint32_t secondCount = bind::LayerCount(second);
        for (uint32_t j = 0; j < secondCount; ++j)
        {
            const SMLayer& layer = second->m_layers[j];
            for (uint32_t i = 0; i < slots; ++i)
            {
                if (static_cast<uint32_t>(self->m_layers[i].m_textureId) != layer.m_textureId)
                    continue;
                Aim(cursors[i], second, layer);
                if (j == 0)
                    start = static_cast<int32_t>(i);
                break;
            }
        }

        // Where the second half starts: below the first (side rows), or beside it (side texels).
        int32_t offset = 0;
        if (self->m_unkFlags & kPairAbove)
        {
            offset = side * side;
            if (reduced)
                offset >>= 2;
        }
        else if (self->m_unkFlags & kPairBeside)
        {
            offset = side;
            if (reduced)
                offset >>= 1;
        }
        UnpackAlphaShadowBits(self, nullptr, texels, offset, pitch, static_cast<uint32_t>(side), cursors, start, ShadowOf(second, shadows),
                              format, static_cast<int32_t>(second->m_header->m_flags & kDoNotFixAlpha));
    }
}
