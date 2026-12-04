// SPDX-License-Identifier: GPL-3.0-or-later
// CWorldScene::UpdateOcclusion (solid chunks first into the occlusion buffer) with the file's 8x8 holes (limits/Holes.hpp).

// baseline: gen/CWorldScene_UpdateOcclusion.gen.cpp 0xf51a124c4932f052

#include "gen/Types.gen.hpp"
#include "limits/Holes.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldOccluder.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/TSList.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto TSList_CMapChunk_TSGetExplicitLink_CMapChunk_UnlinkAll = reinterpret_cast<void(__fastcall*)(TSList_CMapChunk_TSGetExplicitLink_CMapChunk*, void*)>(::wxl::offsets::TSList_Grunt_Timer_Event_TSGetExplicitLink_Grunt_Timer_Event::UnlinkAll);
            inline const auto CWorldOccluder_Recycle = reinterpret_cast<void(__fastcall*)(CWorldOccluder*, void*)>(::wxl::offsets::CWorldOccluder::Recycle);
            inline const auto CMapChunk_ClipBufferUpdate = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*)>(::wxl::offsets::CMapChunk::ClipBufferUpdate);
            inline const auto CWorldOccluder_ClipBufferUpdate = reinterpret_cast<void(__fastcall*)(CWorldOccluder*, void*)>(::wxl::offsets::CWorldOccluder::ClipBufferUpdate);
            inline auto& CWorld_enables = *reinterpret_cast<uint32_t*>(::wxl::offsets::CWorld::enables);
            inline auto& CWorldScene_s_occlusionFarDepth = *reinterpret_cast<float*>(::wxl::offsets::CWorldScene::s_occlusionFarDepth);
            inline auto& CWorldScene_s_occlusionNearDepth = *reinterpret_cast<float*>(::wxl::offsets::CWorldScene::s_occlusionNearDepth);
            inline auto& CWorldScene_sortTable = *reinterpret_cast<CSortTable*>(::wxl::offsets::CWorldScene::sortTable);
        }
    }

    // TSLink<CWorldOccluder>::Next, inlined in Wow.exe: a function of its own here.
    static CWorldOccluder * __cdecl TSLink_CWorldOccluder_Next(TSLink_CWorldOccluder* self)
    {
        using T [[maybe_unused]] = CWorldOccluder;
        return (reinterpret_cast<uintptr_t>(self->m_next) & 1) ? nullptr : self->m_next;
    }

    // TSGetExplicitLink<CWorldOccluder>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CWorldOccluder * __cdecl TSGetExplicitLink_CWorldOccluder_Link(CWorldOccluder * nodeptr, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CWorldOccluder;
        return reinterpret_cast<TSLink_CWorldOccluder*>(reinterpret_cast<uint8_t*>(nodeptr) + linkoffset);
    }

    // TSList<CWorldOccluder, TSGetExplicitLink<CWorldOccluder>>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CWorldOccluder * __cdecl TSList_CWorldOccluder_TSGetExplicitLink_Link(TSList_CWorldOccluder_TSGetExplicitLink_CWorldOccluder* self, CWorldOccluder * ptr)
    {
        using T [[maybe_unused]] = CWorldOccluder;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CWorldOccluder;
        return ptr ? TSGetExplicitLink_CWorldOccluder_Link(ptr, self->m_linkoffset) : &self->m_terminator;
    }

    // TSList<CWorldOccluder, TSGetExplicitLink<CWorldOccluder>>::Next, inlined in Wow.exe: a function of its own here.
    static CWorldOccluder * __cdecl TSList_CWorldOccluder_TSGetExplicitLink_Next(TSList_CWorldOccluder_TSGetExplicitLink_CWorldOccluder* self, CWorldOccluder * ptr)
    {
        using T [[maybe_unused]] = CWorldOccluder;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CWorldOccluder;
        return TSLink_CWorldOccluder_Next(TSList_CWorldOccluder_TSGetExplicitLink_Link(self, ptr));
    }

    // TSLink<CMapChunk>::Next, inlined in Wow.exe: a function of its own here.
    static CMapChunk * __cdecl TSLink_CMapChunk_Next(TSLink_CMapChunk* self)
    {
        using T [[maybe_unused]] = CMapChunk;
        return (reinterpret_cast<uintptr_t>(self->m_next) & 1) ? nullptr : self->m_next;
    }

    // TSGetExplicitLink<CMapChunk>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapChunk * __cdecl TSGetExplicitLink_CMapChunk_Link(CMapChunk * nodeptr, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CMapChunk;
        return reinterpret_cast<TSLink_CMapChunk*>(reinterpret_cast<uint8_t*>(nodeptr) + linkoffset);
    }

    // TSList<CMapChunk, TSGetExplicitLink<CMapChunk>>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapChunk * __cdecl TSList_CMapChunk_TSGetExplicitLink_Link(TSList_CMapChunk_TSGetExplicitLink_CMapChunk* self, CMapChunk * ptr)
    {
        using T [[maybe_unused]] = CMapChunk;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapChunk;
        return ptr ? TSGetExplicitLink_CMapChunk_Link(ptr, self->m_linkoffset) : &self->m_terminator;
    }

    // TSList<CMapChunk, TSGetExplicitLink<CMapChunk>>::Next, inlined in Wow.exe: a function of its own here.
    static CMapChunk * __cdecl TSList_CMapChunk_TSGetExplicitLink_Next(TSList_CMapChunk_TSGetExplicitLink_CMapChunk* self, CMapChunk * ptr)
    {
        using T [[maybe_unused]] = CMapChunk;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapChunk;
        return TSLink_CMapChunk_Next(TSList_CMapChunk_TSGetExplicitLink_Link(self, ptr));
    }

    // TSLink<CMapChunk>::NextLink, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapChunk * __cdecl TSLink_CMapChunk_NextLink(TSLink_CMapChunk* self, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CMapChunk;
        uintptr_t next = reinterpret_cast<uintptr_t>(self->m_next);

        if ((next & 1) || !next) {
            return reinterpret_cast<TSLink_CMapChunk*>(next & ~static_cast<uintptr_t>(1));
        }

        if (linkoffset < 0) {
            linkoffset = reinterpret_cast<uint8_t*>(self) - reinterpret_cast<uint8_t*>(self->m_prevLink->m_next);
        }

        return reinterpret_cast<TSLink_CMapChunk*>(reinterpret_cast<uint8_t*>(self->m_next) + linkoffset);
    }

    // TSLink<CMapChunk>::Unlink, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSLink_CMapChunk_Unlink(TSLink_CMapChunk* self)
    {
        using T [[maybe_unused]] = CMapChunk;
        if (self->m_prevLink) {
            TSLink_CMapChunk_NextLink(self, -1)->m_prevLink = self->m_prevLink;
            self->m_prevLink->m_next = self->m_next;
            self->m_prevLink = nullptr;
            self->m_next = nullptr;
        }
    }

    // TSLink<CWorldOccluder>::NextLink, inlined in Wow.exe: a function of its own here.
    static TSLink_CWorldOccluder * __cdecl TSLink_CWorldOccluder_NextLink(TSLink_CWorldOccluder* self, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CWorldOccluder;
        uintptr_t next = reinterpret_cast<uintptr_t>(self->m_next);

        if ((next & 1) || !next) {
            return reinterpret_cast<TSLink_CWorldOccluder*>(next & ~static_cast<uintptr_t>(1));
        }

        if (linkoffset < 0) {
            linkoffset = reinterpret_cast<uint8_t*>(self) - reinterpret_cast<uint8_t*>(self->m_prevLink->m_next);
        }

        return reinterpret_cast<TSLink_CWorldOccluder*>(reinterpret_cast<uint8_t*>(self->m_next) + linkoffset);
    }

    // TSLink<CWorldOccluder>::Unlink, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSLink_CWorldOccluder_Unlink(TSLink_CWorldOccluder* self)
    {
        using T [[maybe_unused]] = CWorldOccluder;
        if (self->m_prevLink) {
            TSLink_CWorldOccluder_NextLink(self, -1)->m_prevLink = self->m_prevLink;
            self->m_prevLink->m_next = self->m_next;
            self->m_prevLink = nullptr;
            self->m_next = nullptr;
        }
    }

    // TSList<CWorldOccluder, TSGetExplicitLink<CWorldOccluder>>::LinkNode, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSList_CWorldOccluder_TSGetExplicitLink_LinkNode(TSList_CWorldOccluder_TSGetExplicitLink_CWorldOccluder* self, CWorldOccluder * ptr, uint32_t linktype, CWorldOccluder * existingptr)
    {
        using T [[maybe_unused]] = CWorldOccluder;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CWorldOccluder;
        TSLink_CWorldOccluder* link = TSList_CWorldOccluder_TSGetExplicitLink_Link(self, ptr);
        TSLink_CWorldOccluder_Unlink(link);

        TSLink_CWorldOccluder* existinglink = TSList_CWorldOccluder_TSGetExplicitLink_Link(self, existingptr);

        if (linktype == 1) {
            link->m_prevLink = existinglink;
            link->m_next = existinglink->m_next;
            TSLink_CWorldOccluder_NextLink(existinglink, self->m_linkoffset)->m_prevLink = link;
            existinglink->m_next = ptr;
        } else {
            link->m_prevLink = existinglink->m_prevLink;
            link->m_next = existinglink->m_prevLink->m_next;
            existinglink->m_prevLink->m_next = ptr;
            existinglink->m_prevLink = link;
        }
    }

    // TSList<CWorldOccluder, TSGetExplicitLink<CWorldOccluder>>::LinkToTail, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSList_CWorldOccluder_TSGetExplicitLink_LinkToTail(TSList_CWorldOccluder_TSGetExplicitLink_CWorldOccluder* self, CWorldOccluder * ptr)
    {
        using T [[maybe_unused]] = CWorldOccluder;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CWorldOccluder;
        TSList_CWorldOccluder_TSGetExplicitLink_LinkNode(self, ptr, 2, nullptr);
    }

    // TSList<CWorldOccluder, TSGetExplicitLink<CWorldOccluder>>::Head, inlined in Wow.exe: a function of its own here.
    static CWorldOccluder * __cdecl TSList_CWorldOccluder_TSGetExplicitLink_Head(TSList_CWorldOccluder_TSGetExplicitLink_CWorldOccluder* self)
    {
        using T [[maybe_unused]] = CWorldOccluder;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CWorldOccluder;
        return TSLink_CWorldOccluder_Next(&(self->m_terminator));
    }

    // TSList<CMapChunk, TSGetExplicitLink<CMapChunk>>::Head, inlined in Wow.exe: a function of its own here.
    static CMapChunk * __cdecl TSList_CMapChunk_TSGetExplicitLink_Head(TSList_CMapChunk_TSGetExplicitLink_CMapChunk* self)
    {
        using T [[maybe_unused]] = CMapChunk;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapChunk;
        return TSLink_CMapChunk_Next(&(self->m_terminator));
    }

    // CWorldScene::UpdateOcclusion, Wow.exe 0x00793760 (cdecl).
    void __cdecl CWorldScene_UpdateOcclusion(CSortEntry * entry)
    {
        if (!(stock::CWorld_enables & Enable_Culling)) {
            stock::TSList_CMapChunk_TSGetExplicitLink_CMapChunk_UnlinkAll(&(entry->m_holedChunkList), nullptr);

            CWorldOccluder* occluder = TSList_CWorldOccluder_TSGetExplicitLink_Head(&(entry->m_occluderList));

            while (occluder) {
                CWorldOccluder* next = TSList_CWorldOccluder_TSGetExplicitLink_Next(&(entry->m_occluderList), occluder);
                stock::CWorldOccluder_Recycle(occluder, nullptr);
                occluder = next;
            }

            return;
        }

        CMapChunk* chunk = TSList_CMapChunk_TSGetExplicitLink_Head(&(entry->m_holedChunkList));

        while (chunk) {
            CMapChunk* next = TSList_CMapChunk_TSGetExplicitLink_Next(&(entry->m_holedChunkList), chunk);

            // A chunk without any hole (of the 8x8 cells when the file has them) hides what lies behind it.
            if (!limits::AnyHole(chunk->m_header, chunk->m_header->m_flags, chunk->m_header->m_holes)) {
                TSLink_CMapChunk_Unlink(&(chunk->m_sortListLink));

                if (stock::CWorldScene_s_occlusionFarDepth > chunk->m_distToCamera && stock::CWorldScene_s_occlusionNearDepth < chunk->m_distToCamera) {
                    stock::CMapChunk_ClipBufferUpdate(chunk, nullptr);
                }
            }

            chunk = next;
        }

        chunk = TSList_CMapChunk_TSGetExplicitLink_Head(&(entry->m_holedChunkList));

        while (chunk) {
            CMapChunk* next = TSList_CMapChunk_TSGetExplicitLink_Next(&(entry->m_holedChunkList), chunk);
            TSLink_CMapChunk_Unlink(&(chunk->m_sortListLink));
            stock::CMapChunk_ClipBufferUpdate(chunk, nullptr);
            chunk = next;
        }

        CWorldOccluder* occluder = TSList_CWorldOccluder_TSGetExplicitLink_Head(&(entry->m_occluderList));

        while (occluder) {
            CWorldOccluder* next = TSList_CWorldOccluder_TSGetExplicitLink_Next(&(entry->m_occluderList), occluder);
            stock::CWorldOccluder_ClipBufferUpdate(occluder, nullptr);

            if (stock::CWorld_enables & Enable_PortalVis) {
                TSList_CWorldOccluder_TSGetExplicitLink_LinkToTail(&(stock::CWorldScene_sortTable.m_visibleOccluderList), occluder);
            } else {
                stock::CWorldOccluder_Recycle(occluder, nullptr);
            }

            occluder = next;
        }
    }
}
