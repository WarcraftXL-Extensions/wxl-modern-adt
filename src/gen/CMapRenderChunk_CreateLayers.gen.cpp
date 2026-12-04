// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::CreateLayers. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CMapRenderChunk_CreateLayer = reinterpret_cast<void(__fastcall*)(CMapRenderChunk*, void*, CMapArea *, SMLayer *, int32_t)>(::wxl::offsets::CMapRenderChunk::CreateLayer);
            inline auto& CMap_header = *reinterpret_cast<SMMapHeader*>(::wxl::offsets::CMap::header);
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

    // CMapRenderChunk::CreateLayers, Wow.exe 0x007B9770 (thiscall).
    void __fastcall CMapRenderChunk_CreateLayers(CMapRenderChunk* self, void* /* edx */)
    {
        int32_t chunkCount = 1;

        if (stock::CMap_header.m_flags & 0x4) {
            chunkCount = 2;
        }

        for (int32_t i = 0; i < chunkCount; i++) {
            CMapChunk* chunk = self->m_mapChunks[i];

            if (!chunk) {
                continue;
            }

            CMapArea* area = static_cast<CMapArea*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(chunk->m_parentLinkList))->m_ref);
            SMChunk* header = chunk->m_header;

            if (!header->m_nLayers) {
                continue;
            }

            SMLayer* layer = chunk->m_layers;

            for (uint32_t j = 0; j < header->m_nLayers; j++) {
                stock::CMapRenderChunk_CreateLayer(self, nullptr, area, layer, i != 0);
                layer++;
            }
        }

        self->m_renderFlags |= 0x20;
    }
}
