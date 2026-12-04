// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::FreeArea. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/free/O.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto ObjectFree = reinterpret_cast<void(__cdecl*)(uint32_t, uint32_t)>(::wxl::offsets::ObjectFree);
            inline auto& CMap_areaHeap = *reinterpret_cast<uint32_t **>(::wxl::offsets::CMap::areaHeap);
        }
    }

    // TSLink<CMapBaseObj>::NextLink, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapBaseObj * __cdecl TSLink_CMapBaseObj_NextLink(TSLink_CMapBaseObj* self, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CMapBaseObj;
        uintptr_t next = reinterpret_cast<uintptr_t>(self->m_next);

        if ((next & 1) || !next) {
            return reinterpret_cast<TSLink_CMapBaseObj*>(next & ~static_cast<uintptr_t>(1));
        }

        if (linkoffset < 0) {
            linkoffset = reinterpret_cast<uint8_t*>(self) - reinterpret_cast<uint8_t*>(self->m_prevLink->m_next);
        }

        return reinterpret_cast<TSLink_CMapBaseObj*>(reinterpret_cast<uint8_t*>(self->m_next) + linkoffset);
    }

    // TSLink<CMapBaseObj>::Unlink, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSLink_CMapBaseObj_Unlink(TSLink_CMapBaseObj* self)
    {
        using T [[maybe_unused]] = CMapBaseObj;
        if (self->m_prevLink) {
            TSLink_CMapBaseObj_NextLink(self, -1)->m_prevLink = self->m_prevLink;
            self->m_prevLink->m_next = self->m_next;
            self->m_prevLink = nullptr;
            self->m_next = nullptr;
        }
    }

    // CMap::FreeArea, Wow.exe 0x007C00A0 (cdecl).
    void __cdecl CMap_FreeArea(CMapArea * area)
    {
        TSLink_CMapBaseObj_Unlink(&(area->m_lameAssLink));
        [&](void* wxl_o) { return reinterpret_cast<void*(__fastcall*)(void*, void*, uint32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[0])(wxl_o, nullptr, 0); }(area);
        stock::ObjectFree(*stock::CMap_areaHeap, area->m_objectIndex);
    }
}
