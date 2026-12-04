// SPDX-License-Identifier: GPL-3.0-or-later
// CWorldScene::CullChunks (drawn and occluding chunks) with the file's 8x8 holes (limits/Holes.hpp).

// baseline: gen/CWorldScene_CullChunks.gen.cpp 0x47b12a924f9827e0

#include "gen/Types.gen.hpp"
#include "limits/Holes.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CFrustum.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldOcclusion.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/CWorldView.hpp"
#include "wxl/offsets/TSList.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CFrustum_Cull_009839E0 = reinterpret_cast<uint32_t(__fastcall*)(CFrustum*, void*, const CAaBox &)>(::wxl::offsets::CFrustum::Cull);
            inline const auto CWorldOcclusion_QueryVolumes = reinterpret_cast<uint32_t(__cdecl*)(CAaSphere *)>(::wxl::offsets::CWorldOcclusion::QueryVolumes);
            inline const auto CWorldOcclusion_QueryBuffer = reinterpret_cast<uint32_t(__cdecl*)(CAaBox *, uint8_t)>(::wxl::offsets::CWorldOcclusion::QueryBuffer_78FDC0);
            inline const auto CWorldScene_CullDoodadsExterior = reinterpret_cast<void(__cdecl*)(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink *, uint8_t)>(::wxl::offsets::CWorldScene::CullDoodadsExterior);
            inline const auto CWorldView_GetFadeLevelForDistance = reinterpret_cast<int16_t(__cdecl*)(float)>(::wxl::offsets::CWorldView::GetFadeLevelForDistance);
            inline const auto CMapChunk_RenderPrep = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*)>(::wxl::offsets::CMapChunk::RenderPrep);
            inline const auto TSList_CMapRenderChunk_TSGetExplicitLink_CMapRenderChunk_LinkToTail = reinterpret_cast<void(__fastcall*)(TSList_CMapRenderChunk_TSGetExplicitLink_CMapRenderChunk*, void*, CMapRenderChunk *)>(::wxl::offsets::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
            inline const auto TSList_CMapChunk_TSGetExplicitLink_CMapChunk_LinkToTail = reinterpret_cast<void(__fastcall*)(TSList_CMapChunk_TSGetExplicitLink_CMapChunk*, void*, CMapChunk *)>(::wxl::offsets::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
            inline const auto CMapChunk_GetVertexPosition = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*, int32_t, C3Vector *)>(::wxl::offsets::CMapChunk::GetVertexPosition);
            inline const auto CWorldScene_DistanceToCamPlaneXY = reinterpret_cast<double(__cdecl*)(const C3Vector *)>(::wxl::offsets::CWorldScene::DistanceToCamPlaneXY);
            inline auto& CWorld_enables = *reinterpret_cast<uint32_t*>(::wxl::offsets::CWorld::enables);
            inline CWFrustum* const CWorldScene_frustumStack = reinterpret_cast<CWFrustum*>(::wxl::offsets::CWorldScene::frustumStack);
            inline auto& CWorldScene_frustumIndex = *reinterpret_cast<int32_t*>(::wxl::offsets::CWorldScene::frustumIndex);
            inline auto& CWorldScene_s_chunksRendered = *reinterpret_cast<uint32_t*>(::wxl::offsets::CWorldScene::s_chunksRendered);
            inline auto& CWorldScene_sortTable = *reinterpret_cast<CSortTable*>(::wxl::offsets::CWorldScene::sortTable);
            inline const int32_t* const CMapChunk_cornerVertexIndex = reinterpret_cast<const int32_t*>(::wxl::offsets::CMapChunk::cornerVertexIndex);
            inline auto& CMapChunk_nearCornerIndex = *reinterpret_cast<int32_t*>(::wxl::offsets::CMapChunk::nearCornerIndex);
        }
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self, float x, float y, float z)
    {
        self->x = x;
        self->y = y;
        self->z = z;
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

    // CMath::fint_, inlined in Wow.exe: a function of its own here.
    static int32_t __cdecl CMath_fint(float f)
    {
        return static_cast<int32_t>(lrintf(f));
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

    // TSList<CMapChunk, TSGetExplicitLink<CMapChunk>>::LinkNode, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSList_CMapChunk_TSGetExplicitLink_LinkNode(TSList_CMapChunk_TSGetExplicitLink_CMapChunk* self, CMapChunk * ptr, uint32_t linktype, CMapChunk * existingptr)
    {
        using T [[maybe_unused]] = CMapChunk;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapChunk;
        TSLink_CMapChunk* link = TSList_CMapChunk_TSGetExplicitLink_Link(self, ptr);
        TSLink_CMapChunk_Unlink(link);

        TSLink_CMapChunk* existinglink = TSList_CMapChunk_TSGetExplicitLink_Link(self, existingptr);

        if (linktype == 1) {
            link->m_prevLink = existinglink;
            link->m_next = existinglink->m_next;
            TSLink_CMapChunk_NextLink(existinglink, self->m_linkoffset)->m_prevLink = link;
            existinglink->m_next = ptr;
        } else {
            link->m_prevLink = existinglink->m_prevLink;
            link->m_next = existinglink->m_prevLink->m_next;
            existinglink->m_prevLink->m_next = ptr;
            existinglink->m_prevLink = link;
        }
    }

    // TSList<CMapChunk, TSGetExplicitLink<CMapChunk>>::LinkToTail, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSList_CMapChunk_TSGetExplicitLink_LinkToTail(TSList_CMapChunk_TSGetExplicitLink_CMapChunk* self, CMapChunk * ptr)
    {
        using T [[maybe_unused]] = CMapChunk;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapChunk;
        TSList_CMapChunk_TSGetExplicitLink_LinkNode(self, ptr, 2, nullptr);
    }

    // TSList<CMapChunk, TSGetExplicitLink<CMapChunk>>::Head, inlined in Wow.exe: a function of its own here.
    static CMapChunk * __cdecl TSList_CMapChunk_TSGetExplicitLink_Head(TSList_CMapChunk_TSGetExplicitLink_CMapChunk* self)
    {
        using T [[maybe_unused]] = CMapChunk;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapChunk;
        return TSLink_CMapChunk_Next(&(self->m_terminator));
    }

    // CWorldScene::CullChunks, Wow.exe 0x00799D40 (cdecl).
    void __cdecl CWorldScene_CullChunks(CSortEntry * entry, uint32_t index)
    {
        C3Vector corner = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, 0.0f, 0.0f, 0.0f); return wxl_t; }();
        int32_t occlude = (stock::CWorld_enables & Enable_Culling) && index < 63;

        CMapChunk* chunk = TSList_CMapChunk_TSGetExplicitLink_Head(&(entry->m_mapChunkList));

        while (chunk) {
            CMapChunk* next = TSList_CMapChunk_TSGetExplicitLink_Next(&(entry->m_mapChunkList), chunk);
            TSLink_CMapChunk_Unlink(&(chunk->m_sortListLink));

            if (stock::CFrustum_Cull_009839E0(&(stock::CWorldScene_frustumStack[stock::CWorldScene_frustumIndex]), nullptr, chunk->m_bbox) && !stock::CWorldOcclusion_QueryVolumes(&chunk->m_sphere) && !stock::CWorldOcclusion_QueryBuffer(&chunk->m_bbox, 0)) {
                stock::CWorldScene_CullDoodadsExterior(&chunk->m_doodadDefLinkList, stock::CWorldView_GetFadeLevelForDistance(chunk->m_distToCamera));

                if (stock::CFrustum_Cull_009839E0(&(stock::CWorldScene_frustumStack[stock::CWorldScene_frustumIndex]), nullptr, chunk->m_bbox2) && !stock::CWorldOcclusion_QueryBuffer(&chunk->m_bbox2, 0)) {
                    // Drawn unless every cell is a hole.
                    if (!limits::AllHoles(chunk->m_header, chunk->m_header->m_flags, chunk->m_header->m_holes)) {
                        stock::CWorldScene_s_chunksRendered++;
                        stock::CMapChunk_RenderPrep(chunk, nullptr);

                        CMapRenderChunk* renderChunk = chunk->m_renderChunk;

                        if (renderChunk) {
                            uint32_t layerCount = (renderChunk->m_unkFlags & 8) ? renderChunk->m_layersCount : 0;
                            uint32_t variant = 0;

                            if (layerCount) {
                                uint32_t flags = renderChunk->m_renderFlags;
                                variant = (flags & 1) ? ((flags & 4) | 2) >> 1 : (flags >> 1) & 2;
                            }

                            stock::TSList_CMapRenderChunk_TSGetExplicitLink_CMapRenderChunk_LinkToTail(&(stock::CWorldScene_sortTable.m_renderChunkList[4 * layerCount + variant]), nullptr, chunk->m_renderChunk);
                        }
                    }

                    if (occlude) {
                        // A chunk with any hole hides nothing: kept apart from the occluding ones.
                        if (limits::AnyHole(chunk->m_header, chunk->m_header->m_flags, chunk->m_header->m_holes)) {
                            stock::TSList_CMapChunk_TSGetExplicitLink_CMapChunk_LinkToTail(&(stock::CWorldScene_sortTable.m_table[index].m_holedChunkList), nullptr, chunk);
                        } else {
                            stock::CMapChunk_GetVertexPosition(chunk, nullptr, stock::CMapChunk_cornerVertexIndex[stock::CMapChunk_nearCornerIndex], &corner);

                            int32_t bucket = 0;
                            // Wow.exe's own returns the distance unrounded on the x87 and CullChunks takes it so: read
                            // as a double, compared and scaled before the store (native/X87.hpp).
                            const double distance = stock::CWorldScene_DistanceToCamPlaneXY(&corner);

                            if (!(distance > 0.0) || (bucket = CMath_fint(static_cast<float>(distance * 0.029999999f) - 0.5f)) < 64) {
                                TSList_CMapChunk_TSGetExplicitLink_LinkToTail(&(stock::CWorldScene_sortTable.m_table[bucket].m_holedChunkList), chunk);
                            }
                        }
                    }
                }
            }

            chunk = next;
        }
    }
}
