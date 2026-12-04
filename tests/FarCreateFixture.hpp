// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up split tile for the far doodads' tests: its _obj0 and _obj1, its chunks made through the native CreateRefs,
// the client's doodad maker, link maker and doodad table stood in for, the camera set in Wow.exe's own globals.

#pragma once

#include "FakeClient.hpp"
#include "bind/SplitArea.hpp"
#include "far/Records.hpp"
#include "far/Select.hpp"
#include "client/Types.hpp"
#include "native/FarCreate.hpp"
#include "native/Natives.hpp"

#include "wxl/formats/Chunks.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapDoodadDef.hpp"
#include "wxl/offsets/FrameTime.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/World.hpp"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace farfix
{
    using namespace wxl_modern_adt;
    using namespace wxl_modern_adt::client;
    namespace dist = wxl_modern_adt::distance;
    namespace off = wxl::offsets;
    using Bytes = std::vector<uint8_t>;

    // --- the client's doodads, links and table, stood in for ---
    inline std::map<uint32_t, CMapDoodadDef*> g_defs;      ///< by uniqueId
    inline std::map<const void*, uint32_t> g_uidOf;
    inline std::map<uint32_t, uint8_t> g_clientLevel;      ///< the level the client gives a doodad once prepared
    inline bool g_prepare = true;

    inline CMapDoodadDef* __cdecl CreateDoodadDef(const char*, SMDoodadDef* record, C3Vector*)
    {
        CMapDoodadDef*& def = g_defs[record->m_uniqueId];
        if (!def)
        {
            def = static_cast<CMapDoodadDef*>(std::calloc(1, sizeof(CMapDoodadDef)));
            def->m_fadeLevel = g_clientLevel.count(record->m_uniqueId) ? g_clientLevel[record->m_uniqueId] : 4;
            def->m_flags = g_prepare ? MAPOBJ_FLAG_PREPARED : static_cast<MapObjFlag>(0);
            g_uidOf[def] = record->m_uniqueId;
        }
        return def;
    }
    inline int g_links = 0, g_purged = 0;  ///< links alive, doodads freed
    inline CMapBaseObjLink* __cdecl AllocLink(CMapBaseObj* owner)
    {
        auto* link = static_cast<CMapBaseObjLink*>(std::calloc(1, sizeof(CMapBaseObjLink)));
        link->m_owner = owner;
        ++owner->m_refCount;
        ++g_links;
        return link;
    }
    /// CMap::FreeBaseObjLink: out of the list it is in (by its ref link), its owner's count down.
    inline void __cdecl FreeLink(CMapBaseObjLink* link)
    {
        TSLink_CMapBaseObjLink* self = &link->m_refLink;
        if (self->m_prevLink)
        {
            const uintptr_t next = reinterpret_cast<uintptr_t>(self->m_next);
            auto* nextLink = (next & 1) || !next
                                 ? reinterpret_cast<TSLink_CMapBaseObjLink*>(next & ~static_cast<uintptr_t>(1))
                                 : reinterpret_cast<TSLink_CMapBaseObjLink*>(next + offsetof(CMapBaseObjLink, m_refLink));
            nextLink->m_prevLink = self->m_prevLink;
            self->m_prevLink->m_next = self->m_next;
        }
        --link->m_owner->m_refCount;
        std::free(link);
        --g_links;
    }
    /// CMapDoodadDef::Purge: the doodad goes once nothing links it.
    inline void __cdecl PurgeDef(CMapDoodadDef* def)
    {
        if (def->m_refCount)
            return;
        const uint32_t uid = g_uidOf[def];
        g_defs.erase(uid);
        g_uidOf.erase(def);
        std::free(def);
        ++g_purged;
    }
    inline CMapDoodadDef* __fastcall FindDef(void*, void*, uint32_t uniqueId, const HASHKEY_DWORD&)
    {
        const auto at = g_defs.find(uniqueId);
        return at == g_defs.end() ? nullptr : at->second;
    }

    inline void Install()
    {
        using wxl::stock::Stub;
        fake::Install(reinterpret_cast<const void*>(&native::CMapArea_AsyncCallback));
        Stub(off::CMap::CreateDoodadDef_7BECD0, reinterpret_cast<const void*>(&CreateDoodadDef));
        Stub(off::CMap::AllocBaseObjLink, reinterpret_cast<const void*>(&AllocLink));
        Stub(off::TSHashTable_CMapDoodadDef_HASHKEY_DWORD::Ptr, reinterpret_cast<const void*>(&FindDef));
        Stub(off::CMap::FreeBaseObjLink, reinterpret_cast<const void*>(&FreeLink));
        Stub(off::CMapDoodadDef::Purge, reinterpret_cast<const void*>(&PurgeDef));
    }

    // --- the camera, in Wow.exe's globals: looking along +x, every frustum corner on its axis (stretch 1) ---
    inline void Camera(float x, float y, float z, float farClip = 1277.0f)
    {
        const float camera[3] = {x, y, z};
        std::memcpy(reinterpret_cast<void*>(off::CWorldScene::s_camPos), camera, sizeof camera);
        std::memcpy(reinterpret_cast<void*>(off::World::s_currentWorldPos), camera, sizeof camera);
        *reinterpret_cast<float*>(off::World::s_farClip) = farClip;
        const float dir[3] = {1.0f, 0.0f, 0.0f};
        std::memcpy(reinterpret_cast<void*>(off::CWorldScene::camVec), dir, sizeof dir);
        auto* corners = reinterpret_cast<float(*)[3]>(off::CWorldScene::s_frustumCorners);
        for (int i = 0; i < 8; ++i)
            corners[i][0] = x + (i < 4 ? 1.0f : farClip), corners[i][1] = y, corners[i][2] = z;
    }
    inline void Ordered(bool on) { *reinterpret_cast<uint32_t*>(off::CMap::header) = on ? 0x8u : 0u; }
    inline void Loading(bool on) { *reinterpret_cast<int32_t*>(off::CMap::bPreload) = on ? 1 : 0; }

    // --- a tile: doodads with a far box side each (negative: no far record), chunks with their refs ---
    struct Doodad
    {
        uint32_t uniqueId;
        uint32_t model;  ///< index into the model names
        float side;      ///< its far box's largest side (negative: none in _obj1)
    };

    inline void Put(Bytes& out, const char (&tag)[5], const void* data, size_t size)
    {
        const uint32_t head[2] = {wxl::formats::Tag(tag), static_cast<uint32_t>(size)};
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
        out.insert(out.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    }

    struct Tile
    {
        CMapArea* area = nullptr;
        bind::SplitArea* split = nullptr;
        Bytes obj0;
        std::vector<dist::DoodadRecord> records;
        std::string names;
        std::vector<uint32_t> nameOffsets;
    };

    inline Tile MakeTile(int32_t x, int32_t y, const std::vector<Doodad>& doodads, const std::map<uint32_t, std::vector<uint32_t>>& chunkRefs)
    {
        Tile t;
        for (uint32_t m = 0; m < 8; ++m)
        {
            char name[64];
            std::snprintf(name, sizeof name, "world\\far\\model%u.m2", m);
            t.nameOffsets.push_back(static_cast<uint32_t>(t.names.size()));
            t.names += name;
            t.names += '\0';
            fake::g_files[name] = {};
        }
        Bytes obj1;
        const uint32_t version = 18;
        std::vector<dist::DoodadRecord> farRecords;
        std::vector<dist::FarBounds> farBoxes;
        for (const Doodad& d : doodads)
        {
            const dist::DoodadRecord r = {d.model, d.uniqueId, {16.0f, 5.0f, 16.0f}, {0, 0, 0}, 1024, 0};
            t.records.push_back(r);
            // The client's level once loaded: its far box's, unless a test gives another.
            if (!g_clientLevel.count(d.uniqueId))
                g_clientLevel[d.uniqueId] = static_cast<uint8_t>(d.side < 0.0f ? 4 : dist::SafeSizeLevel(d.side, dist::kClientInitial, 0.1f));
            if (d.side < 0.0f)
                continue;
            dist::DoodadRecord f = r;
            f.flags |= 0x20;
            farRecords.push_back(f);
            farBoxes.push_back({{0.0f, 0.0f, 0.0f, d.side, d.side * 0.5f, d.side * 0.25f}, d.side});
        }
        Put(obj1, "MVER", &version, 4);
        Put(obj1, "MLDD", farRecords.data(), farRecords.size() * sizeof(dist::DoodadRecord));
        Put(obj1, "MLDX", farBoxes.data(), farBoxes.size() * sizeof(dist::FarBounds));

        Put(t.obj0, "MVER", &version, 4);
        Put(t.obj0, "MMDX", t.names.data(), t.names.size());
        Put(t.obj0, "MMID", t.nameOffsets.data(), t.nameOffsets.size() * 4);
        Put(t.obj0, "MDDF", t.records.data(), t.records.size() * sizeof(dist::DoodadRecord));

        t.area = static_cast<CMapArea*>(std::calloc(1, sizeof(CMapArea)));
        t.area->m_index = {x, y};
        t.split = bind::BeginSplit(t.area);
        bind::SplitChunks* chunks = bind::MakeChunks(t.split);
        for (const auto& [chunk, refs] : chunkRefs)
        {
            Bytes mcnk;
            Put(mcnk, "MCRD", refs.data(), refs.size() * 4);
            chunks->obj0[chunk] = static_cast<uint32_t>(t.obj0.size());
            Put(t.obj0, "MCNK", mcnk.data(), mcnk.size());
        }
        // The client's fields as ProcessSplit points them (into the kept _obj0), the far file as its read leaves it.
        bind::SplitFile& obj0 = t.split->files[bind::kObj0];
        obj0.buffer = fake::AllocBuffer(static_cast<int32_t>(t.obj0.size()));
        std::memcpy(obj0.buffer, t.obj0.data(), t.obj0.size());
        obj0.size = static_cast<uint32_t>(t.obj0.size());
        const uint8_t* base = static_cast<const uint8_t*>(obj0.buffer);
        auto at = [&](size_t offset) { return const_cast<uint8_t*>(base + offset); };
        size_t offset = 8 + 4 + 8;
        t.area->m_m2FileNames = reinterpret_cast<char*>(at(offset));
        offset += t.names.size() + 8;
        t.area->m_modelFilenamesOffsets = reinterpret_cast<uint32_t*>(at(offset));
        offset += t.nameOffsets.size() * 4 + 8;
        t.area->m_doodadDef = reinterpret_cast<SMDoodadDef*>(at(offset));
        t.area->m_doodadDefCount = static_cast<int32_t>(t.records.size());
        t.split->m2NamesSize = static_cast<uint32_t>(t.names.size());
        t.split->m2NameCount = static_cast<uint32_t>(t.nameOffsets.size());
        bind::SplitFile& farFile = t.split->files[bind::kObj1];
        farFile.buffer = fake::AllocBuffer(static_cast<int32_t>(obj1.size()));
        std::memcpy(farFile.buffer, obj1.data(), obj1.size());
        farFile.size = static_cast<uint32_t>(obj1.size());
        native::TakeFarFile(t.area, *t.split);
        return t;
    }

    /// Chunk i of an area, its box given (world x, y, z min then max), made as Create makes it (refs last).
    inline CMapChunk* MakeChunkIn(CMapArea* area, uint32_t i, const float (&box)[6])
    {
        auto* chunk = static_cast<CMapChunk*>(std::calloc(1, sizeof(CMapChunk)));
        auto* parent = static_cast<CMapBaseObjLink*>(std::calloc(1, sizeof(CMapBaseObjLink)));
        parent->m_ref = area;
        chunk->m_type = 4;
        chunk->m_parentLinkList.m_terminator.m_next = parent;
        chunk->m_aIndex = {static_cast<int32_t>(i % 16), static_cast<int32_t>(i / 16)};
        chunk->m_bbox.b = {box[0], box[1], box[2]};
        chunk->m_bbox.t = {box[3], box[4], box[5]};
        for (auto* list : {&chunk->m_doodadDefLinkList, &chunk->m_mapObjDefLinkList})
        {
            list->m_linkoffset = offsetof(CMapBaseObjLink, m_refLink);
            list->m_terminator.m_prevLink = &list->m_terminator;
            list->m_terminator.m_next = reinterpret_cast<CMapBaseObjLink*>(reinterpret_cast<uintptr_t>(&list->m_terminator) | 1);
        }
        native::CMapChunk_CreateRefs(chunk, nullptr, area, nullptr, 0, 0);
        return chunk;
    }

    inline CMapChunk* MakeChunk(const Tile& t, uint32_t i, const float (&box)[6]) { return MakeChunkIn(t.area, i, box); }

    /// The uniqueIds of a chunk's doodad list, in its order.
    inline std::vector<uint32_t> Listed(const CMapChunk* chunk)
    {
        std::vector<uint32_t> out;
        const auto& list = chunk->m_doodadDefLinkList;
        for (CMapBaseObjLink* link = list.m_terminator.m_next; !(reinterpret_cast<uintptr_t>(link) & 1) && link;)
        {
            out.push_back(g_uidOf[link->m_owner]);
            link = link->m_refLink.m_next;
        }
        return out;
    }
}
