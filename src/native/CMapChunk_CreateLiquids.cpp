// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::CreateLiquids with a tile's liquids bound to the client's tables and read in every vertex format (bind/Liquids).

// baseline: gen/CMapChunk_CreateLiquids.gen.cpp 0x6dbfe1bd3a831a4c

#include "gen/Types.gen.hpp"
#include "bind/Liquids.hpp"

#include "wxl/Log.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CBitArray.hpp"
#include "wxl/offsets/CChunkLiquid.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CChunkLiquid_Purge = reinterpret_cast<void(__fastcall*)(CChunkLiquid*, void*)>(::wxl::offsets::CChunkLiquid::Purge);
            inline const auto CMap_FreeChunkLiquid = reinterpret_cast<void(__cdecl*)(CChunkLiquid *)>(::wxl::offsets::CMap::FreeChunkLiquid);
            inline const auto CMap_AllocChunkLiquid = reinterpret_cast<CChunkLiquid *(__cdecl*)()>(::wxl::offsets::CMap::AllocChunkLiquid);
            inline const auto SMemAlloc = reinterpret_cast<void *(__stdcall*)(size_t, const char *, int32_t, uint32_t)>(::wxl::offsets::SMemAlloc);
            inline const auto Liquid_CChunkVertexData_ctor = reinterpret_cast<void(__fastcall*)(Liquid::CChunkVertexData*, void*, const uint8_t *, uint32_t)>(::wxl::offsets::Liquid::CChunkVertexData::ctor);
            inline const auto CChunkLiquid_CreateVertXY = reinterpret_cast<void(__fastcall*)(CChunkLiquid*, void*)>(::wxl::offsets::CChunkLiquid::CreateVertXY);
            inline const auto Liquid_CAreaData_HasData = reinterpret_cast<bool(__fastcall*)(Liquid::CAreaData*, void*)>(::wxl::offsets::Liquid::CAreaData::HasData);
            inline const auto Liquid_CAreaData_GetChunkDesc = reinterpret_cast<const SMLiquidChunkDesc *(__fastcall*)(Liquid::CAreaData*, void*, uint32_t, uint32_t)>(::wxl::offsets::Liquid::CAreaData::GetChunkDesc);
            inline const auto CBitArray_SetRawData = reinterpret_cast<void(__fastcall*)(CBitArray*, void*, char *, uint32_t, bool)>(::wxl::offsets::CBitArray::SetRawData);
            inline const auto Liquid_CAreaData_GetDeepTable = reinterpret_cast<const uint8_t *(__fastcall*)(Liquid::CAreaData*, void*, const SMLiquidChunkDesc *)>(::wxl::offsets::Liquid::CAreaData::GetDeepTable);
            inline const auto Liquid_CAreaData_GetFishableTable = reinterpret_cast<const uint8_t *(__fastcall*)(Liquid::CAreaData*, void*, const SMLiquidChunkDesc *)>(::wxl::offsets::Liquid::CAreaData::GetFishableTable);
            inline const auto Liquid_CAreaData_GetInstanceDesc = reinterpret_cast<const SMLiquidInstance *(__fastcall*)(Liquid::CAreaData*, void*, const SMLiquidChunkDesc *, uint32_t)>(::wxl::offsets::Liquid::CAreaData::GetInstanceDesc);
            inline const auto Liquid_CInstanceVertexData_ctor = reinterpret_cast<void(__fastcall*)(Liquid::CInstanceVertexData*, void*, const Liquid::CAreaData *, const SMLiquidInstance *)>(::wxl::offsets::Liquid::CInstanceVertexData::ctor);
            inline const auto Liquid_CAreaData_GetExistsTable = reinterpret_cast<const uint8_t *(__fastcall*)(Liquid::CAreaData*, void*, const SMLiquidInstance *)>(::wxl::offsets::Liquid::CAreaData::GetExistsTable);
            inline const auto CMapChunk_GetLiquidBounds = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*, CAaBox &)>(::wxl::offsets::CMapChunk::GetLiquidBounds);
            inline auto& s_mapId = *reinterpret_cast<int32_t*>(::wxl::offsets::s_mapId);
            inline auto& g_liquidTypeDB = *reinterpret_cast<WowClientDB_LiquidTypeRec*>(::wxl::offsets::g_liquidTypeDB);
            inline auto& g_liquidMaterialDB = *reinterpret_cast<WowClientDB_LiquidMaterialRec*>(::wxl::offsets::g_liquidMaterialDB);
        }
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

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self, float x, float y, float z)
    {
        self->x = x;
        self->y = y;
        self->z = z;
    }

    // TSLink<CChunkLiquid>::NextLink, inlined in Wow.exe: a function of its own here.
    static TSLink_CChunkLiquid * __cdecl TSLink_CChunkLiquid_NextLink(TSLink_CChunkLiquid* self, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CChunkLiquid;
        uintptr_t next = reinterpret_cast<uintptr_t>(self->m_next);

        if ((next & 1) || !next) {
            return reinterpret_cast<TSLink_CChunkLiquid*>(next & ~static_cast<uintptr_t>(1));
        }

        if (linkoffset < 0) {
            linkoffset = reinterpret_cast<uint8_t*>(self) - reinterpret_cast<uint8_t*>(self->m_prevLink->m_next);
        }

        return reinterpret_cast<TSLink_CChunkLiquid*>(reinterpret_cast<uint8_t*>(self->m_next) + linkoffset);
    }

    // TSLink<CChunkLiquid>::Unlink, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSLink_CChunkLiquid_Unlink(TSLink_CChunkLiquid* self)
    {
        using T [[maybe_unused]] = CChunkLiquid;
        if (self->m_prevLink) {
            TSLink_CChunkLiquid_NextLink(self, -1)->m_prevLink = self->m_prevLink;
            self->m_prevLink->m_next = self->m_next;
            self->m_prevLink = nullptr;
            self->m_next = nullptr;
        }
    }

    // TSList<CChunkLiquid, TSGetExplicitLink<CChunkLiquid>>::LinkNode, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSList_CChunkLiquid_TSGetExplicitLink_LinkNode(TSList_CChunkLiquid_TSGetExplicitLink_CChunkLiquid* self, CChunkLiquid * ptr, uint32_t linktype, CChunkLiquid * existingptr)
    {
        using T [[maybe_unused]] = CChunkLiquid;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CChunkLiquid;
        TSLink_CChunkLiquid* link = TSList_CChunkLiquid_TSGetExplicitLink_Link(self, ptr);
        TSLink_CChunkLiquid_Unlink(link);

        TSLink_CChunkLiquid* existinglink = TSList_CChunkLiquid_TSGetExplicitLink_Link(self, existingptr);

        if (linktype == 1) {
            link->m_prevLink = existinglink;
            link->m_next = existinglink->m_next;
            TSLink_CChunkLiquid_NextLink(existinglink, self->m_linkoffset)->m_prevLink = link;
            existinglink->m_next = ptr;
        } else {
            link->m_prevLink = existinglink->m_prevLink;
            link->m_next = existinglink->m_prevLink->m_next;
            existinglink->m_prevLink->m_next = ptr;
            existinglink->m_prevLink = link;
        }
    }

    // TSList<CChunkLiquid, TSGetExplicitLink<CChunkLiquid>>::LinkToTail, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSList_CChunkLiquid_TSGetExplicitLink_LinkToTail(TSList_CChunkLiquid_TSGetExplicitLink_CChunkLiquid* self, CChunkLiquid * ptr)
    {
        using T [[maybe_unused]] = CChunkLiquid;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CChunkLiquid;
        TSList_CChunkLiquid_TSGetExplicitLink_LinkNode(self, ptr, 2, nullptr);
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

    // WowClientDB<LiquidMaterialRec>::GetRecord, inlined in Wow.exe: a function of its own here.
    static LiquidMaterialRec * __cdecl WowClientDB_LiquidMaterialRec_GetRecord(WowClientDB_LiquidMaterialRec* self, int32_t id)
    {
        using T [[maybe_unused]] = LiquidMaterialRec;
        if (id < self->m_minID || id > self->m_maxID) {
            return nullptr;
        }

        return self->m_recordsById[id - self->m_minID];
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

    // CMapChunk::CreateLiquids, Wow.exe 0x007C5690 (thiscall).
    void __fastcall CMapChunk_CreateLiquids(CMapChunk* self, void* /* edx */, bool a3)
    {
        CChunkLiquid* liquid = TSList_CChunkLiquid_TSGetExplicitLink_Head(&(self->m_liquidChunkLinkList));

        while (liquid) {
            TSLink_CChunkLiquid_Unlink(&(liquid->m_chunkLink));
            stock::CChunkLiquid_Purge(liquid, nullptr);
            stock::CMap_FreeChunkLiquid(liquid);
            liquid = TSList_CChunkLiquid_TSGetExplicitLink_Next(&(self->m_liquidChunkLinkList), liquid);
        }

        SMLiquidChunk* mclq = self->m_liquid;

        if (mclq) {
            uint32_t flag = 4;

            for (uint32_t i = 0; i < 4; i++) {
                if (flag & self->m_header->m_flags) {
                    uint32_t type = i + 1;

                    if (stock::s_mapId == 530 && i == 2) {
                        type = 15;
                    }

                    LiquidTypeRec* typeRec = WowClientDB_LiquidTypeRec_GetRecord(&(stock::g_liquidTypeDB), type);
                    LiquidMaterialRec* materialRec = WowClientDB_LiquidMaterialRec_GetRecord(&(stock::g_liquidMaterialDB), typeRec->m_materialID);

                    CChunkLiquid* chunkLiquid = stock::CMap_AllocChunkLiquid();
                    TSList_CChunkLiquid_TSGetExplicitLink_LinkToTail(&(self->m_liquidChunkLinkList), chunkLiquid);
                    chunkLiquid->m_type = type;
                    chunkLiquid->m_owner = self;
                    chunkLiquid->m_vertexFormat = materialRec->m_lvf;
                    chunkLiquid->m_topLeftCoords = self->m_topLeftCoords;
                    chunkLiquid->m_height = *reinterpret_cast<C2Vector*>(&mclq->m_minHeight);

                    uint8_t* verts = reinterpret_cast<uint8_t*>(mclq->m_verts);
                    chunkLiquid->m_tileBegin.x = 0;
                    chunkLiquid->m_tileBegin.y = 0;
                    chunkLiquid->m_tileEnd.x = 8;
                    chunkLiquid->m_tileEnd.y = 8;

                    void* mem = stock::SMemAlloc(sizeof(Liquid::CChunkVertexData), ".\\MapChunk.cpp", 0, 0);
                    Liquid::CChunkVertexData* vertexData = mem ? (stock::Liquid_CChunkVertexData_ctor(static_cast<Liquid::CChunkVertexData*>(mem), nullptr, verts, chunkLiquid->m_vertexFormat), static_cast<Liquid::CChunkVertexData*>(mem)) : nullptr;
                    chunkLiquid->m_tiles = reinterpret_cast<uint8_t*>(&mclq->m_tiles);
                    chunkLiquid->m_vertexData = vertexData;
                    mclq++;

                    stock::CChunkLiquid_CreateVertXY(chunkLiquid, nullptr);
                }

                flag *= 2;
            }
        }

        CMapArea* area = static_cast<CMapArea*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(self->m_parentLinkList))->m_ref);

        if (area->m_liquid && stock::Liquid_CAreaData_HasData((Liquid::CAreaData*)(area->m_liquid), nullptr) &&
            limits::ChunkFits(bind::LiquidsOf(area->m_liquid), self->m_aIndex.x + 16 * self->m_aIndex.y)) {
            const SMLiquidChunkDesc* chunkDesc = stock::Liquid_CAreaData_GetChunkDesc((Liquid::CAreaData*)(area->m_liquid), nullptr, self->m_aIndex.x, self->m_aIndex.y);
            stock::CBitArray_SetRawData(&(self->m_deepBits), nullptr, const_cast<char*>(reinterpret_cast<const char*>(stock::Liquid_CAreaData_GetDeepTable((Liquid::CAreaData*)(area->m_liquid), nullptr, chunkDesc))), 64, false);
            stock::CBitArray_SetRawData(&(self->m_fishableBits), nullptr, const_cast<char*>(reinterpret_cast<const char*>(stock::Liquid_CAreaData_GetFishableTable((Liquid::CAreaData*)(area->m_liquid), nullptr, chunkDesc))), 64, false);

            for (uint32_t i = 0; i < chunkDesc->m_layerCount; i++) {
                const SMLiquidInstance* instance = stock::Liquid_CAreaData_GetInstanceDesc((Liquid::CAreaData*)(area->m_liquid), nullptr, chunkDesc, i);
                // Only an instance the client's tables and the tile's data can take: its type has a row, its
                // vertex format is known, its blocks lie inside the data.
                const int32_t format = bind::BindInstance(area->m_liquid, instance);

                if (format < 0) {
                    continue;
                }

                bind::CountBound(instance->m_liquidType, format);
                CChunkLiquid* chunkLiquid = stock::CMap_AllocChunkLiquid();
                TSList_CChunkLiquid_TSGetExplicitLink_LinkToTail(&(self->m_liquidChunkLinkList), chunkLiquid);
                chunkLiquid->m_owner = self;
                chunkLiquid->m_type = instance->m_liquidType;
                chunkLiquid->m_vertexFormat = format;
                chunkLiquid->m_topLeftCoords = self->m_topLeftCoords;
                chunkLiquid->m_height = *reinterpret_cast<const C2Vector*>(&instance->m_minHeight);

                uint8_t yOffset = instance->m_yOffset;
                uint8_t xOffset = instance->m_xOffset;
                chunkLiquid->m_tileBegin.x = yOffset;
                chunkLiquid->m_tileBegin.y = xOffset;
                chunkLiquid->m_tileEnd.x = yOffset + instance->m_height;
                chunkLiquid->m_tileEnd.y = xOffset + instance->m_width;

                if (bind::ClientReads(instance, format)) {
                    void* mem = stock::SMemAlloc(sizeof(Liquid::CInstanceVertexData), ".\\MapChunk.cpp", 0, 0);
                    chunkLiquid->m_vertexData = mem ? (stock::Liquid_CInstanceVertexData_ctor(static_cast<Liquid::CInstanceVertexData*>(mem), nullptr, area->m_liquid, instance), static_cast<Liquid::CInstanceVertexData*>(mem)) : nullptr;
                } else {
                    // A format the client's reader does not read where the file keeps it: the format reader.
                    chunkLiquid->m_vertexData = bind::NewInstanceVertices(area->m_liquid, instance, format);
                }

                uint32_t tileCount = instance->m_width * instance->m_height;
                stock::CBitArray_SetRawData(&(chunkLiquid->m_tileBits), nullptr, const_cast<char*>(reinterpret_cast<const char*>(stock::Liquid_CAreaData_GetExistsTable((Liquid::CAreaData*)(area->m_liquid), nullptr, instance))), tileCount, false);
                stock::CChunkLiquid_CreateVertXY(chunkLiquid, nullptr);
            }

            // A chunk that holds instances of more than one liquid type (a puddle of water beside a sludge, one on the tiles the
            // other leaves) draws each with its own material: told for the first chunks, for what the eye reads as a seam.
            {
                static uint32_t s_mixed = 0;
                uint32_t types[8];
                uint32_t found = 0;
                bool differ = false;
                for (CChunkLiquid* l = TSList_CChunkLiquid_TSGetExplicitLink_Head(&(self->m_liquidChunkLinkList)); l && found < 8;
                     l = TSList_CChunkLiquid_TSGetExplicitLink_Next(&(self->m_liquidChunkLinkList), l)) {
                    types[found] = static_cast<uint32_t>(l->m_type);
                    differ = differ || types[found] != types[0];
                    found++;
                }
                if (differ && ++s_mixed <= 24) {
                    ::wxl::Log::Info("liquids: chunk ({}, {}) of its tile holds {} instances of several types: {} {} {} {}",
                                     self->m_aIndex.x, self->m_aIndex.y, found, types[0], found > 1 ? types[1] : 0, found > 2 ? types[2] : 0, found > 3 ? types[3] : 0);
                }
            }
        }

        if (!TSList_CChunkLiquid_TSGetExplicitLink_Head(&(self->m_liquidChunkLinkList))) {
            self->m_liquidBounds.b = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, 3.4028235e38f, 3.4028235e38f, 3.4028235e38f); return wxl_t; }();
            self->m_liquidBounds.t = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, -3.4028235e38f, -3.4028235e38f, -3.4028235e38f); return wxl_t; }();
        } else {
            stock::CMapChunk_GetLiquidBounds((CMapChunk*)(self), nullptr, self->m_liquidBounds);
        }
    }
}
