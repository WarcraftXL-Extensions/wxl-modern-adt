// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::GetChunkFacets. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CAaBox.hpp"
#include "wxl/offsets/CFrustum.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/free/G.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CFrustum_Translate = reinterpret_cast<void(__fastcall*)(CFrustum*, void*, const C3Vector &)>(::wxl::offsets::CFrustum::Translate);
            inline const auto CMapChunk_Intersect_007D8E00 = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*, CiRect *, const CFrustum *, TSGrowableArray_CFacet *)>(::wxl::offsets::CMapChunk::Intersect_7D8E00);
            inline const auto CMap_GetChunkLiquidFacets = reinterpret_cast<bool(__cdecl*)(CMapChunk *, CWFrustum *, CiRect *, CChunkLiquid *, World::FacetData *)>(::wxl::offsets::CMap::GetChunkLiquidFacets_7A3D50);
            inline const auto CAaBox_Bounding = reinterpret_cast<CAaBox*(__cdecl*)(CAaBox*, const C3Vector *, uint32_t)>(::wxl::offsets::CAaBox::Bounding);
            inline const auto CAaBox_Intersects = reinterpret_cast<bool(__fastcall*)(CAaBox*, void*, const CAaBox &)>(::wxl::offsets::CAaBox::Intersects);
            inline const auto CM2Model_GetCollisionFacets = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, const CAaBox &, const C44Matrix &, TSGrowableArray_CFacet &)>(::wxl::offsets::CM2Model::GetCollisionFacets);
            inline CMapArea ** const CMap_m_areaTable = reinterpret_cast<CMapArea **>(::wxl::offsets::CMap::m_areaTable);
            inline auto& g_liquidTypeDB = *reinterpret_cast<WowClientDB_LiquidTypeRec*>(::wxl::offsets::g_liquidTypeDB);
            inline auto& CMap_s_queryTag = *reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_queryTag);
        }
    }

    // TSBaseArray<CFacet>::Count, inlined in Wow.exe: a function of its own here.
    static uint32_t __cdecl TSBaseArray_CFacet_Count(TSBaseArray_CFacet* self)
    {
        using T [[maybe_unused]] = CFacet;
        return self->m_count;
    }

    // CiRect::CiRect, inlined in Wow.exe: a function of its own here.
    static void __cdecl CiRect_ctor(CiRect* self)
    {
        self->minY = 0;
        self->minX = 0;
        self->maxY = 0;
        self->maxX = 0;
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self, float x, float y, float z)
    {
        self->x = x;
        self->y = y;
        self->z = z;
    }

    // TSLink<CChunkLiquid>::Next, inlined in Wow.exe: a function of its own here.
    static CChunkLiquid * __cdecl TSLink_CChunkLiquid_Next(TSLink_CChunkLiquid* self)
    {
        using T [[maybe_unused]] = CChunkLiquid;
        return (reinterpret_cast<uintptr_t>(self->m_next) & 1) ? nullptr : self->m_next;
    }

    // TSGetExplicitLink<CChunkLiquid>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CChunkLiquid * __cdecl TSGetExplicitLink_CChunkLiquid_Link(CChunkLiquid * nodeptr, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CChunkLiquid;
        return reinterpret_cast<TSLink_CChunkLiquid*>(reinterpret_cast<uint8_t*>(nodeptr) + linkoffset);
    }

    // TSList<CChunkLiquid, TSGetExplicitLink<CChunkLiquid>>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CChunkLiquid * __cdecl TSList_CChunkLiquid_TSGetExplicitLink_Link(TSList_CChunkLiquid_TSGetExplicitLink_CChunkLiquid* self, CChunkLiquid * ptr)
    {
        using T [[maybe_unused]] = CChunkLiquid;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CChunkLiquid;
        return ptr ? TSGetExplicitLink_CChunkLiquid_Link(ptr, self->m_linkoffset) : &self->m_terminator;
    }

    // TSList<CChunkLiquid, TSGetExplicitLink<CChunkLiquid>>::Next, inlined in Wow.exe: a function of its own here.
    static CChunkLiquid * __cdecl TSList_CChunkLiquid_TSGetExplicitLink_Next(TSList_CChunkLiquid_TSGetExplicitLink_CChunkLiquid* self, CChunkLiquid * ptr)
    {
        using T [[maybe_unused]] = CChunkLiquid;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CChunkLiquid;
        return TSLink_CChunkLiquid_Next(TSList_CChunkLiquid_TSGetExplicitLink_Link(self, ptr));
    }

    // TSLink<CMapBaseObjLink>::Next, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSLink_CMapBaseObjLink_Next(TSLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        return (reinterpret_cast<uintptr_t>(self->m_next) & 1) ? nullptr : self->m_next;
    }

    // TSGetExplicitLink<CMapBaseObjLink>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapBaseObjLink * __cdecl TSGetExplicitLink_CMapBaseObjLink_Link(CMapBaseObjLink * nodeptr, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        return reinterpret_cast<TSLink_CMapBaseObjLink*>(reinterpret_cast<uint8_t*>(nodeptr) + linkoffset);
    }

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapBaseObjLink * __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_Link(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self, CMapBaseObjLink * ptr)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        return ptr ? TSGetExplicitLink_CMapBaseObjLink_Link(ptr, self->m_linkoffset) : &self->m_terminator;
    }

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::Next, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_Next(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self, CMapBaseObjLink * ptr)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        return TSLink_CMapBaseObjLink_Next(TSList_CMapBaseObjLink_TSGetExplicitLink_Link(self, ptr));
    }

    // TSList<CChunkLiquid, TSGetExplicitLink<CChunkLiquid>>::Head, inlined in Wow.exe: a function of its own here.
    static CChunkLiquid * __cdecl TSList_CChunkLiquid_TSGetExplicitLink_Head(TSList_CChunkLiquid_TSGetExplicitLink_CChunkLiquid* self)
    {
        using T [[maybe_unused]] = CChunkLiquid;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CChunkLiquid;
        return TSLink_CChunkLiquid_Next(&(self->m_terminator));
    }

    // WowClientDB<LiquidTypeRec>::GetRecord, inlined in Wow.exe: a function of its own here.
    static LiquidTypeRec * __cdecl WowClientDB_LiquidTypeRec_GetRecord(WowClientDB_LiquidTypeRec* self, int32_t id)
    {
        using T [[maybe_unused]] = LiquidTypeRec;
        if (id < self->m_minID || id > self->m_maxID) {
            return nullptr;
        }

        return self->m_recordsById[id - self->m_minID];
    }

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::Head, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_Head(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        return TSLink_CMapBaseObjLink_Next(&(self->m_terminator));
    }

    // CMap::GetChunkFacets, Wow.exe 0x007A5330 (cdecl).
    bool __cdecl CMap_GetChunkFacets(int32_t chunkX, int32_t chunkY, CiRect * subRect, CFrustum * frustum, World::FacetData * facets, uint32_t flags)
    {
        uint32_t first = TSBaseArray_CFacet_Count(&(facets->facets));
        CMapArea* area = stock::CMap_m_areaTable[((chunkX >> 4) & 0x3F) + (((chunkY >> 4) & 0x3F) << 6)];

        if (!area || area->m_asyncObject) {
            return false;
        }

        CMapChunk* chunk = area->m_mapChunks[16 * (chunkY & 0xF) + (chunkX & 0xF)];

        if (!chunk) {
            return false;
        }

        CiRect rect = [&] { CiRect wxl_t; CiRect_ctor(&wxl_t); return wxl_t; }();
        rect.minY = subRect->minY - 8 * chunkY;
        rect.minX = subRect->minX - 8 * chunkX;
        rect.maxY = subRect->maxY - 8 * chunkY;
        rect.maxX = subRect->maxX - 8 * chunkX;

        if (rect.minY < 0) {
            rect.minY = 0;
        }

        if (rect.minX < 0) {
            rect.minX = 0;
        }

        if (rect.maxY >= 8) {
            rect.maxY = 7;
        }

        if (rect.maxX >= 8) {
            rect.maxX = 7;
        }

        CWFrustum localFrustum(*frustum);
        stock::CFrustum_Translate(&(localFrustum), nullptr, [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, -chunk->m_topLeftCoords.x, -chunk->m_topLeftCoords.y, -chunk->m_topLeftCoords.z); return wxl_t; }());

        if (flags & 0x100) {
            stock::CMapChunk_Intersect_007D8E00(chunk, nullptr, &rect, &localFrustum, &facets->facets);
        }

        if (flags & 0x30000) {
            bool fishableOnly = (flags & 0x10000) && !(flags & 0x20000);

            for (CChunkLiquid* liquid = TSList_CChunkLiquid_TSGetExplicitLink_Head(&(chunk->m_liquidChunkLinkList)); liquid; liquid = TSList_CChunkLiquid_TSGetExplicitLink_Next(&(chunk->m_liquidChunkLinkList), liquid)) {
                if (!fishableOnly || (WowClientDB_LiquidTypeRec_GetRecord(&(stock::g_liquidTypeDB), liquid->m_type)->m_flags & 0x4)) {
                    stock::CMap_GetChunkLiquidFacets(chunk, &localFrustum, &rect, liquid, facets);
                }
            }
        }

        if (flags & 0xF) {
            CAaBox box = [&] { CAaBox wxl_r; stock::CAaBox_Bounding(&wxl_r, frustum->corners, 8); return wxl_r; }();

            for (CMapBaseObjLink* link = TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(chunk->m_doodadDefLinkList)); link; link = TSList_CMapBaseObjLink_TSGetExplicitLink_Next(&(chunk->m_doodadDefLinkList), link)) {
                CMapDoodadDef* def = static_cast<CMapDoodadDef*>(link->m_owner);

                if ((def->m_flags & 0x100) || !(def->m_flags & 0x80) || def->m_unkCounter == stock::CMap_s_queryTag) {
                    continue;
                }

                CM2Model* model = def->m_model;

                if (model && stock::CAaBox_Intersects((CAaBox*)(&(box)), nullptr, def->m_bboxDoodadDef)) {
                    stock::CM2Model_GetCollisionFacets(model, nullptr, box, def->m_mat, facets->facets);
                    def->m_unkCounter = stock::CMap_s_queryTag;
                }
            }
        }

        return first != TSBaseArray_CFacet_Count(&(facets->facets));
    }
}
