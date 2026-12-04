// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::Create. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapChunk.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CMapChunk_ProcessIffChunks = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*, bool)>(::wxl::offsets::CMapChunk::ProcessIffChunks);
            inline const auto CMapChunk_CreateBounds = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*)>(::wxl::offsets::CMapChunk::CreateBounds);
            inline const auto CMapChunk_CreateLiquids = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*, bool)>(::wxl::offsets::CMapChunk::CreateLiquids);
            inline const auto CMapChunk_CreateSoundEmitters = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*, bool)>(::wxl::offsets::CMapChunk::CreateSoundEmitters);
            inline const auto CMapChunk_CreateRefs = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*, CMapArea *, uint32_t *, uint32_t, uint32_t)>(::wxl::offsets::CMapChunk::CreateRefs);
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

    // CMapChunk::Create, Wow.exe 0x007C64B0 (thiscall).
    void __fastcall CMapChunk_Create(CMapChunk* self, void* /* edx */, SIffChunk * headerChunk, bool a3)
    {
        self->m_chunkInfoBeginPtr = reinterpret_cast<uint8_t*>(headerChunk);
        stock::CMapChunk_ProcessIffChunks(self, nullptr, a3);

        self->m_areaId = self->m_header->m_areaid;
        self->m_topLeftCoords.x = 17066.666f - self->m_cOffset.y * 33.333332f;
        self->m_topLeftCoords.y = 17066.666f - self->m_cOffset.x * 33.333332f;
        self->m_topLeftCoords.z = 0.0f;
        self->m_topLeftCoords.z = self->m_header->m_position.z;
        self->m_lowQualityTexMap = self->m_header->m_lowQualityTextureMap;
        self->m_predTexture = reinterpret_cast<uint8_t*>(&self->m_header->m_predTex);

        stock::CMapChunk_CreateBounds(self, nullptr);
        stock::CMapChunk_CreateLiquids(self, nullptr, a3);
        stock::CMapChunk_CreateSoundEmitters(self, nullptr, a3);

        self->m_flags = static_cast<MapObjFlag>(0);

        if (self->m_header->m_flags & 2) {
            self->m_flags = MAPOBJ_FLAG_IMPASSABLE;
        }

        CMapArea* area = static_cast<CMapArea*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(self->m_parentLinkList))->m_ref);
        stock::CMapChunk_CreateRefs(self, nullptr, area, reinterpret_cast<uint32_t*>(self->m_mcrfPtr), self->m_header->m_nDoodadRefs, self->m_header->m_nMapObjRefs);
        area->m_mapChunks[16 * self->m_aIndex.y + self->m_aIndex.x] = self;
        self->m_flags = static_cast<MapObjFlag>(self->m_flags | MAPOBJ_FLAG_PREPARED);
    }
}
