// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::GetLiquidHeight. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CChunkLiquid.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CChunkLiquid_TileExists = reinterpret_cast<bool(__fastcall*)(CChunkLiquid*, void*, uint32_t, uint32_t)>(::wxl::offsets::CChunkLiquid::TileExists);
            inline const auto CChunkLiquid_GetHeight = reinterpret_cast<bool(__fastcall*)(CChunkLiquid*, void*, const C2Vector &, const C2iVector &, float &)>(::wxl::offsets::CChunkLiquid::GetHeight);
        }
    }

    // CMath::fint_, inlined in Wow.exe: a function of its own here.
    static int32_t __cdecl CMath_fint(float f)
    {
        return static_cast<int32_t>(lrintf(f));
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

    // C2Vector::C2Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C2Vector_ctor(C2Vector* self, float x, float y)
    {
        self->x = x;
        self->y = y;
    }

    // TSList<CChunkLiquid, TSGetExplicitLink<CChunkLiquid>>::Head, inlined in Wow.exe: a function of its own here.
    static CChunkLiquid * __cdecl TSList_CChunkLiquid_TSGetExplicitLink_Head(TSList_CChunkLiquid_TSGetExplicitLink_CChunkLiquid* self)
    {
        using T [[maybe_unused]] = CChunkLiquid;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CChunkLiquid;
        return TSLink_CChunkLiquid_Next(&(self->m_terminator));
    }

    // CMapChunk::GetLiquidHeight, Wow.exe 0x007C55D0 (thiscall).
    bool __fastcall CMapChunk_GetLiquidHeight(CMapChunk* self, void* /* edx */, const C2Vector & pos, float * height)
    {
        int32_t x = CMath_fint(pos.x - 0.5f);
        int32_t y = CMath_fint(pos.y - 0.5f);

        C2iVector tile;
        tile.x = x & 7;
        tile.y = y & 7;

        C2Vector frac = [&] { C2Vector wxl_t; C2Vector_ctor(&wxl_t, pos.x - x, pos.y - y); return wxl_t; }();

        for (CChunkLiquid* liquid = TSList_CChunkLiquid_TSGetExplicitLink_Head(&(const_cast<CMapChunk*>(self)->m_liquidChunkLinkList)); liquid; liquid = TSList_CChunkLiquid_TSGetExplicitLink_Next(&(const_cast<CMapChunk*>(self)->m_liquidChunkLinkList), liquid)) {
            if (stock::CChunkLiquid_TileExists((CChunkLiquid*)(liquid), nullptr, tile.x, tile.y) && stock::CChunkLiquid_GetHeight((CChunkLiquid*)(liquid), nullptr, frac, tile, *height)) {
                return true;
            }
        }

        return false;
    }
}
