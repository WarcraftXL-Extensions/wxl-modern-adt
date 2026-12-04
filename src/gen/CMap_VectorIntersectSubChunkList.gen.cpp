// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::VectorIntersectSubChunkList. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CChunkLiquid.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/NTempest.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/O.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CM2Scene_BeginHitTest = reinterpret_cast<void(__fastcall*)(CM2Scene*, void*)>(::wxl::offsets::CM2Scene::BeginHitTest);
            inline const auto CMap_VectorIntersectDoodadDefs = reinterpret_cast<void(__cdecl*)(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink *, uint32_t)>(::wxl::offsets::CMap::VectorIntersectDoodadDefs);
            inline const auto CMap_VectorIntersectEntitys = reinterpret_cast<void(__cdecl*)(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink *, uint32_t)>(::wxl::offsets::CMap::VectorIntersectEntitys);
            inline const auto CMapChunk_Intersect_007D8730 = reinterpret_cast<int32_t(__fastcall*)(CMapChunk*, void*, int32_t, int32_t, const C3Ray &, float *)>(::wxl::offsets::CMapChunk::Intersect);
            inline const auto CChunkLiquid_TileExists = reinterpret_cast<bool(__fastcall*)(CChunkLiquid*, void*, uint32_t, uint32_t)>(::wxl::offsets::CChunkLiquid::TileExists);
            inline const auto NTempest_Intersect = reinterpret_cast<bool(__cdecl*)(const C3Ray &, const C3Vector *, const uint32_t *, float *, C2Vector *, float)>(::wxl::offsets::NTempest::Intersect_9836B0);
            inline const auto op_mul = reinterpret_cast<C3Vector*(__cdecl*)(C3Vector*, const C3Vector &, const C44Matrix &)>(::wxl::offsets::operator_mul_4C21B0);
            inline const auto CM2Scene_EndHitTest = reinterpret_cast<void *(__fastcall*)(CM2Scene*, void*, const C3Vector &, const C3Vector &, float &, int32_t)>(::wxl::offsets::CM2Scene::EndHitTest);
            inline const auto CM2Scene_EndHitTestCollisionWorld = reinterpret_cast<void *(__fastcall*)(CM2Scene*, void*, const C3Vector &, const C3Vector &, float &)>(::wxl::offsets::CM2Scene::EndHitTestCollisionWorld);
            inline auto& CMap_scCollideList = *reinterpret_cast<TSGrowableArray_unsignedint*>(::wxl::offsets::CMap::scCollideList);
            inline auto& CMap_cCount = *reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::cCount);
            inline auto& World_s_m2Scene = *reinterpret_cast<CM2Scene **>(::wxl::offsets::World::s_m2Scene);
            inline CMapArea ** const CMap_m_areaTable = reinterpret_cast<CMapArea **>(::wxl::offsets::CMap::m_areaTable);
            inline auto& g_liquidTypeDB = *reinterpret_cast<WowClientDB_LiquidTypeRec*>(::wxl::offsets::g_liquidTypeDB);
            inline auto& CWorldScene_camTransportView = *reinterpret_cast<C44Matrix*>(::wxl::offsets::CWorldScene::camTransportView);
        }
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

    // CMap::VectorIntersectSubChunkList, Wow.exe 0x007A3570 (cdecl).
    bool __cdecl CMap_VectorIntersectSubChunkList(C3Vector * start, C3Vector * end, float * distance, uint32_t flags, CMapChunk ** hitChunk)
    {
        uint32_t* entry = stock::CMap_scCollideList.m_data;
        uint32_t lastY = entry[0] & 0x2000;
        uint32_t lastX = entry[1] & 0x2000;
        uint32_t remaining = stock::CMap_cCount;
        CMapChunk* chunk = nullptr;
        CMapChunk* bestChunk = nullptr;
        uint32_t modelFlags = flags & 0x40F0000F;

        if (modelFlags) {
            stock::CM2Scene_BeginHitTest(stock::World_s_m2Scene, nullptr);
        }

        float dx = end->x - start->x;
        float dy = end->y - start->y;
        float dz = end->z - start->z;
        C3Vector origin = *start;
        float invLength = 1.0f / sqrt(dz * dz + dy * dy + dx * dx);
        C3Vector dir = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, dx * invLength, dy * invLength, invLength * dz); return wxl_t; }();
        float bestDist = *distance;

        while (remaining) {
            uint32_t cellX = entry[0];
            uint32_t cellY = entry[1];
            remaining -= 2;
            entry += 2;

            if (cellX > 0x2000 || cellY > 0x2000) {
                break;
            }

            if ((cellX & 0x1FF8) != lastX || (cellY & 0x1FF8) != lastY) {
                CMapArea* area = stock::CMap_m_areaTable[64 * ((cellY >> 7) & 0x3F) + ((cellX >> 7) & 0x3F)];

                if (!area || area->m_asyncObject) {
                    break;
                }

                chunk = area->m_mapChunks[16 * ((cellY >> 3) & 0xF) + ((cellX >> 3) & 0xF)];

                if (!chunk) {
                    break;
                }

                lastX = cellX & 0x1FF8;
                lastY = cellY & 0x1FF8;
                origin.x = start->x - chunk->m_topLeftCoords.x;
                origin.y = start->y - chunk->m_topLeftCoords.y;
                origin.z = start->z - chunk->m_topLeftCoords.z;

                if (modelFlags) {
                    stock::CMap_VectorIntersectDoodadDefs(&chunk->m_doodadDefLinkList, flags);
                }

                if (flags & 0x40F00000) {
                    stock::CMap_VectorIntersectEntitys(&chunk->m_entityLinkList, flags);
                }
            }

            uint32_t subX = cellX & 7;
            uint32_t subY = cellY & 7;
            C3Ray ray;
            ray.origin = origin;
            ray.dir = dir;

            if (flags & 0x100) {
                float t = 3.4028235e38f;

                if (stock::CMapChunk_Intersect_007D8730(chunk, nullptr, subX, subY, ray, &t)) {
                    float dist = t * invLength;

                    if (bestDist > dist && dist >= 0.0f) {
                        bestDist = dist;
                        bestChunk = chunk;
                    }
                }
            }

            if (flags & 0x30000) {
                int32_t checkType = (flags & 0x10000) && !(flags & 0x20000);

                for (CChunkLiquid* liquid = TSList_CChunkLiquid_TSGetExplicitLink_Head(&(chunk->m_liquidChunkLinkList)); liquid; liquid = TSList_CChunkLiquid_TSGetExplicitLink_Next(&(chunk->m_liquidChunkLinkList), liquid)) {
                    if (checkType && !(WowClientDB_LiquidTypeRec_GetRecord(&(stock::g_liquidTypeDB), liquid->m_type)->m_flags & 4)) {
                        continue;
                    }

                    if (!stock::CChunkLiquid_TileExists((CChunkLiquid*)(liquid), nullptr, subX, subY)) {
                        continue;
                    }

                    uint32_t tilesY = liquid->m_tileEnd.y - liquid->m_tileBegin.y + 1;
                    uint32_t vertsY = liquid->m_tileEnd.y - liquid->m_tileBegin.y + 2;
                    uint32_t base = subX + tilesY * (subY - liquid->m_tileBegin.x) - liquid->m_tileBegin.y;
                    uint32_t pattern[6] = { 0, vertsY, tilesY, 0, 1, vertsY };

                    for (uint32_t i = 0; i < 2; i++) {
                        float t = 0.0f;
                        uint32_t tri[3] = { base + pattern[3 * i], base + pattern[3 * i + 1], base + pattern[3 * i + 2] };

                        if (stock::NTempest_Intersect(ray, liquid->m_verts, tri, &t, nullptr, 0.0099999998f)) {
                            float dist = t * invLength;

                            if (bestDist > dist && dist >= 0.0f) {
                                bestDist = dist;
                                bestChunk = chunk;
                            }
                        }
                    }
                }
            }
        }

        if (modelFlags) {
            if (flags & 0x16000AE) {
                C3Vector localStart = [&] { C3Vector wxl_r; stock::op_mul(&wxl_r, *start, stock::CWorldScene_camTransportView); return wxl_r; }();
                C3Vector localEnd = [&] { C3Vector wxl_r; stock::op_mul(&wxl_r, *end, stock::CWorldScene_camTransportView); return wxl_r; }();
                stock::CM2Scene_EndHitTest(stock::World_s_m2Scene, nullptr, localStart, localEnd, bestDist, 0);
            } else {
                stock::CM2Scene_EndHitTestCollisionWorld(stock::World_s_m2Scene, nullptr, *start, *end, bestDist);
            }
        }

        if (bestDist >= *distance) {
            return false;
        }

        *distance = bestDist;

        if (hitChunk) {
            *hitChunk = bestChunk;
        }

        return true;
    }
}
