// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::CreateShadowTex at the tile's alpha scale (a split tile's _tex0 MAMP), unshadowed without a shadow map.

// baseline: gen/CMapRenderChunk_CreateShadowTex.gen.cpp 0x4245a24dd3eb5ecb

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapRenderChunk.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CMapRenderChunk_ExpandShadowBitsToTexelsMip = reinterpret_cast<void(__stdcall*)(uint16_t *, uint32_t, uint8_t *)>(::wxl::offsets::CMapRenderChunk::ExpandShadowBitsToTexelsMip);
            inline const auto CMapRenderChunk_ExpandShadowBitsToTexels = reinterpret_cast<void(__stdcall*)(uint16_t *, uint32_t, uint8_t *)>(::wxl::offsets::CMapRenderChunk::ExpandShadowBitsToTexels);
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

    // CMapRenderChunk::CreateShadowTex, Wow.exe 0x007B9950 (thiscall).
    void __fastcall CMapRenderChunk_CreateShadowTex(CMapRenderChunk* self, void* /* edx */)
    {
        CMapChunk* chunk = self->m_mapChunks[0];
        uint8_t* shadowMap = nullptr;

        if (chunk->m_header->m_flags & 0x1) {
            shadowMap = chunk->m_shadowMap;
        }

        // No shadow map (none in the file): the texels of an unshadowed one, where Wow.exe's expanders would read
        // through null.
        static const uint8_t kNoShadow[64 * 64 / 8] = {};

        if (!shadowMap) {
            shadowMap = const_cast<uint8_t*>(kNoShadow);
        }

        CMapArea* area = static_cast<CMapArea*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(chunk->m_parentLinkList))->m_ref);
        uint32_t size = 64 >> bind::MampValue(area);

        if (self->m_renderFlags & 0x8) {
            stock::CMapRenderChunk_ExpandShadowBitsToTexelsMip(reinterpret_cast<uint16_t*>(stock::CMapRenderChunk_s_defaultTex), size, shadowMap);
        } else {
            stock::CMapRenderChunk_ExpandShadowBitsToTexels(reinterpret_cast<uint16_t*>(stock::CMapRenderChunk_s_defaultTex), size, shadowMap);
        }
    }
}
