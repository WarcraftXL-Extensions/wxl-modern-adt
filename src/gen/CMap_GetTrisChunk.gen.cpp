// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::GetTrisChunk. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CChunkLiquid.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CiRect.hpp"
#include "wxl/offsets/free/G.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CiRect_op_and_set = reinterpret_cast<CiRect*(__fastcall*)(CiRect*, void*, CiRect*, const CiRect &)>(::wxl::offsets::CiRect::operator_263D);
            inline const auto CMap_GetTriSubchunk = reinterpret_cast<bool(__cdecl*)(CMapChunk *, const CiRect *, const CAaBox *)>(::wxl::offsets::CMap::GetTriSubchunk);
            inline const auto CChunkLiquid_GetTris = reinterpret_cast<bool(__fastcall*)(CChunkLiquid*, void*, World::TriData *, const CAaBox &, const CiRect &)>(::wxl::offsets::CChunkLiquid::GetTris_7CE960);
            inline CMapArea ** const CMap_m_areaTable = reinterpret_cast<CMapArea **>(::wxl::offsets::CMap::m_areaTable);
            inline auto& CMap_s_chunkRectBuilt = *reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_chunkRectBuilt);
            inline auto& CMap_s_chunkRect = *reinterpret_cast<CiRect*>(::wxl::offsets::CMap::s_chunkRect);
            inline auto& g_liquidTypeDB = *reinterpret_cast<WowClientDB_LiquidTypeRec*>(::wxl::offsets::g_liquidTypeDB);
        }
    }

    // CiRect::CiRect, inlined in Wow.exe: a function of its own here.
    static void __cdecl CiRect_ctor(CiRect* self, int32_t minY, int32_t minX, int32_t maxY, int32_t maxX)
    {
        self->minY = minY;
        self->minX = minX;
        self->maxY = maxY;
        self->maxX = maxX;
    }

    // CiRect::CiRect, inlined in Wow.exe: a function of its own here.
    static void __cdecl CiRect_ctor(CiRect* self)
    {
        self->minY = 0;
        self->minX = 0;
        self->maxY = 0;
        self->maxX = 0;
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

    // CMap::GetTrisChunk, Wow.exe 0x007A6630 (cdecl).
    bool __cdecl CMap_GetTrisChunk(int32_t chunkX, int32_t chunkY, const CiRect & cellRect, const CAaBox & box, World::TriData * triData, uint32_t flags)
    {
        CMapArea* area = stock::CMap_m_areaTable[64 * ((chunkY >> 4) & 0x3F) + ((chunkX >> 4) & 0x3F)];

        if (!area || area->m_asyncObject) {
            return false;
        }

        CMapChunk* chunk = area->m_mapChunks[(chunkX & 0xF) + 16 * (chunkY & 0xF)];

        if (!chunk) {
            return false;
        }

        CAaBox localBox = box;
        localBox.b.x = localBox.b.x - chunk->m_topLeftCoords.x;
        localBox.b.y = localBox.b.y - chunk->m_topLeftCoords.y;
        localBox.b.z = localBox.b.z - chunk->m_topLeftCoords.z;
        localBox.t.x = localBox.t.x - chunk->m_topLeftCoords.x;
        localBox.t.y = localBox.t.y - chunk->m_topLeftCoords.y;
        localBox.t.z = localBox.t.z - chunk->m_topLeftCoords.z;
        bool result = false;
        if (!(stock::CMap_s_chunkRectBuilt & 0x1)) { stock::CMap_s_chunkRectBuilt |= 0x1; CiRect_ctor(&stock::CMap_s_chunkRect, 0, 0, 7, 7); }
        CiRect rect = [&] { CiRect wxl_t; CiRect_ctor(&wxl_t); return wxl_t; }();
        rect.minY = cellRect.minY - 8 * chunkY;
        rect.minX = cellRect.minX - 8 * chunkX;
        rect.maxY = cellRect.maxY - 8 * chunkY;
        rect.maxX = cellRect.maxX - 8 * chunkX;
        [&] { CiRect wxl_r; stock::CiRect_op_and_set(&(rect), nullptr, &wxl_r, stock::CMap_s_chunkRect); return wxl_r; }();

        if (flags & 0x100) {
            result = stock::CMap_GetTriSubchunk(chunk, &rect, &localBox);
        }

        if (flags & 0x30000) {
            bool oceanOnly = (flags & 0x10000) && !(flags & 0x20000);

            for (CChunkLiquid* liquid = TSList_CChunkLiquid_TSGetExplicitLink_Head(&(chunk->m_liquidChunkLinkList)); liquid; liquid = TSList_CChunkLiquid_TSGetExplicitLink_Next(&(chunk->m_liquidChunkLinkList), liquid)) {
                if (oceanOnly && !(WowClientDB_LiquidTypeRec_GetRecord(&(stock::g_liquidTypeDB), liquid->m_type)->m_flags & 0x4)) {
                    continue;
                }

                result |= stock::CChunkLiquid_GetTris(liquid, nullptr, triData, localBox, rect);
            }
        }

        return result;
    }
}
