// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::CreateChunkLayerTex at the tile's alpha scale (a split tile's _tex0 MAMP).

// baseline: gen/CMapRenderChunk_CreateChunkLayerTex.gen.cpp 0x399d4ed2d1e14eb5

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorld.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CMapRenderChunk_UnpackAlphaBits = reinterpret_cast<void(__fastcall*)(CMapRenderChunk*, void*, void *, uint32_t, CMapRenderChunk_SLayerAlpha *, uint8_t *, int32_t, int32_t)>(::wxl::offsets::CMapRenderChunk::UnpackAlphaBits);
            inline auto& CMap_header = *reinterpret_cast<SMMapHeader*>(::wxl::offsets::CMap::header);
            inline auto& CWorld_enables = *reinterpret_cast<uint32_t*>(::wxl::offsets::CWorld::enables);
            inline uint32_t* const CMapRenderChunk_s_defaultTex = reinterpret_cast<uint32_t*>(::wxl::offsets::CMapRenderChunk::s_defaultTex);
        }
    }

    // TSLink<CMapBaseObjLink>::Next, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSLink_CMapBaseObjLink_Next(TSLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        return (reinterpret_cast<uintptr_t>(self->m_next) & 1) ? nullptr : self->m_next;
    }

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::Head, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_Head(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        return TSLink_CMapBaseObjLink_Next(&(self->m_terminator));
    }

    // CMapRenderChunk::CreateChunkLayerTex, Wow.exe 0x007B9890 (thiscall).
    void __fastcall CMapRenderChunk_CreateChunkLayerTex(CMapRenderChunk* self, void* /* edx */, CMapRenderChunkLayer * layer)
    {
        int32_t genFormat = 3;

        if (stock::CMap_header.m_flags & 0x4) {
            genFormat = 2;
        }

        CMapChunk* chunk = self->m_mapChunks[0];
        SMLayer* chunkLayer = &chunk->m_layers[static_cast<uint16_t>(layer->m_layerIndex)];
        uint32_t layerFlags = chunkLayer->m_flags;
        uint8_t* alphaData = nullptr;

        if (layerFlags & 0x100) {
            alphaData = &chunk->m_additionalShadowmap[chunkLayer->m_offsetInMCAL];
        }

        uint32_t chunkFlags = chunk->m_header->m_flags;
        uint8_t* shadowMap = nullptr;

        if ((chunkFlags & 0x1) && (stock::CWorld_enables & Enable_Shadow)) {
            shadowMap = chunk->m_shadowMap;
        }

        CMapRenderChunk_SLayerAlpha layerAlpha;
        layerAlpha.m_flags = layerFlags;
        layerAlpha.m_alphaData = alphaData;

        CMapArea* area = static_cast<CMapArea*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(chunk->m_parentLinkList))->m_ref);
        stock::CMapRenderChunk_UnpackAlphaBits(self, nullptr, stock::CMapRenderChunk_s_defaultTex, 64 >> bind::MampValue(area), &layerAlpha, shadowMap, genFormat, chunkFlags & 0x8000);
    }
}
