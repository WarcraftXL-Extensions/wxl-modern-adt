// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::CreateRefs replaced whole: the placements a terrain chunk references made and linked to it, map objects
// (MODF) first, then doodads (M2, MDDF). A destructible building gives no placement, only (for one building) a world
// proxy. A split tile's refs come from its _obj0 MCNK (MCRW, MCRD), its names by FileDataID or from _obj0's tables, a
// placement whose file is absent left out; its far doodads may wait (FarCreate). SplitPlacement names a split tile's
// placement for these refs and for the far pass.

#include "bind/ChunkLayers.hpp"
#include "bind/FileCheck.hpp"
#include "bind/FileNames.hpp"
#include "bind/SplitArea.hpp"
#include "bind/SplitTile.hpp"
#include "native/FarCreate.hpp"
#include "native/Natives.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapDoodadDef.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cmath>
#include <cstring>
#include <mutex>
#include <set>
#include <span>
#include <tuple>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            inline const auto CreateMapObjDef =
                reinterpret_cast<CMapObjDef*(__cdecl*)(char*, SMMapObjDef*, C3Vector*, bool)>(off::CMap::CreateMapObjDef_7BF460);
            inline const auto CreateDoodadDef =
                reinterpret_cast<CMapDoodadDef*(__cdecl*)(const char*, SMDoodadDef*, C3Vector*)>(off::CMap::CreateDoodadDef_7BECD0);
            inline const auto AllocBaseObjLink = reinterpret_cast<CMapBaseObjLink*(__cdecl*)(CMapBaseObj*)>(off::CMap::AllocBaseObjLink);
            // The client's shared list tail link (thiscall on the list, the node).
            inline const auto LinkToTail = reinterpret_cast<void(__fastcall*)(void*, void*, void*)>(
                off::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
            inline const auto ExtendBounds =
                reinterpret_cast<void(__cdecl*)(CMapDoodadDef*, CMapChunk*)>(off::CMapDoodadDef::ExtendBounds);
            inline const auto MapObjDefPtr = reinterpret_cast<CMapObjDef*(__fastcall*)(void*, void*, uint32_t, const void*)>(
                off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr);
            inline const auto FindOrCreateDestructibleProxy =
                reinterpret_cast<void(__cdecl*)(CDestructibleProxy*)>(off::World::FindOrCreateDestructibleProxy);
            inline const auto SysMsgPrintf = reinterpret_cast<int32_t(__cdecl*)(int32_t, uint32_t, const char*, ...)>(off::SysMsgPrintf);
            inline CMapObjDef* PlacedMapObjDef(uint32_t uniqueId)
            {
                return MapObjDefPtr(reinterpret_cast<void*>(off::CMap::mapObjDefHash), nullptr, uniqueId,
                                    reinterpret_cast<const void*>(off::CMap::s_mapObjDefHashKey));
            }
            inline const TSExplicitList_CDestructibleProxy_4& DestructibleProxies()
            {
                return *reinterpret_cast<const TSExplicitList_CDestructibleProxy_4*>(off::CMap::s_destructibleProxyList);
            }
        }

        constexpr float kHalfWorld = 17066.666f;
        constexpr uint16_t kDestructible = 0x1;
        constexpr uint16_t kMapObjByFileDataId = 0x8;
        constexpr uint16_t kDoodadByFileDataId = 0x40;
        /// The one destructible building that gets a world proxy here.
        constexpr uint32_t kProxyBuilding = 0x5476ED;
        constexpr float kFlatRadius = 0.001f;
        constexpr float kFlatFallback = 50.0f;
        constexpr int32_t kStatusError = STATUS_ERROR;
        constexpr uint32_t kNameChars = bind::kNameSize - 1;

        uint32_t RefAt(const uint32_t* refs, uint32_t i)
        {
            uint32_t ref;
            std::memcpy(&ref, refs + i, sizeof ref);
            return ref;
        }

        bool Tagged(const void* p) { return !p || (reinterpret_cast<uintptr_t>(p) & 1); }

        /// Whether a destructible proxy of the client's list already holds this building.
        bool HasProxy(uint32_t uniqueId)
        {
            const TSExplicitList_CDestructibleProxy_4& list = stock::DestructibleProxies();
            for (const CDestructibleProxy* p = list.m_terminator.m_next; !Tagged(p); p = p->m_link.m_next)
                if (p->m_uniqueId == uniqueId)
                    return true;
            return false;
        }

        /// The world proxy of the destructible building: its sphere from the record's extents around the world's centre.
        void MakeProxy(const SMMapObjDef& record, const char* name)
        {
            const CAaBox& ext = record.m_extents;
            const double cx = kHalfWorld, cy = kHalfWorld, cz = 0.0f;
            const double lo[3] = {cx - ext.t.z, cy - ext.t.x, cz + ext.b.y};
            const double hi[3] = {cx - ext.b.z, cy - ext.b.x, cz + ext.t.y};

            CDestructibleProxy proxy{};
            proxy.m_sphere.c.x = static_cast<float>((lo[0] + hi[0]) * 0.5);
            proxy.m_sphere.c.y = static_cast<float>((lo[1] + hi[1]) * 0.5);
            proxy.m_sphere.c.z = static_cast<float>((lo[2] + hi[2]) * 0.5);
            proxy.m_uniqueId = record.m_uniqueId;
            const double dx = hi[0] - proxy.m_sphere.c.x;
            const double dy = hi[1] - proxy.m_sphere.c.y;
            const double dz = hi[2] - proxy.m_sphere.c.z;
            const double distance = std::sqrt(dz * dz + dy * dy + dx * dx);
            if (distance < static_cast<double>(kFlatRadius))
            {
                proxy.m_sphere.r = kFlatFallback;
                stock::SysMsgPrintf(kStatusError, 2, "Destructible building WMO(%s) has invalid geobox", name);
            }
            else
                proxy.m_sphere.r = static_cast<float>(distance);
            stock::FindOrCreateDestructibleProxy(&proxy);
        }

        using List = TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink;
        using Link = TSLink_CMapBaseObjLink;

        Link* LinkOf(List& list, CMapBaseObjLink* node)
        {
            return reinterpret_cast<Link*>(reinterpret_cast<uint8_t*>(node) + list.m_linkoffset);
        }

        /// A node put at a list's tail: taken out of any list it is in, then placed before the terminator.
        void AppendLink(List& list, CMapBaseObjLink* node)
        {
            Link* link = LinkOf(list, node);
            if (link->m_prevLink)
            {
                const uintptr_t next = reinterpret_cast<uintptr_t>(link->m_next);
                Link* nextLink = Tagged(link->m_next) ? reinterpret_cast<Link*>(next & ~uintptr_t{1})
                                                      : LinkOf(list, link->m_next);
                if (nextLink)
                    nextLink->m_prevLink = link->m_prevLink;
                link->m_prevLink->m_next = link->m_next;
            }
            Link* last = list.m_terminator.m_prevLink;
            link->m_prevLink = last;
            link->m_next = last->m_next;
            last->m_next = node;
            list.m_terminator.m_prevLink = link;
        }

        /// A chunk's refs: the doodads' and the map objects' lists and counts.
        struct ChunkRefs
        {
            const uint32_t* doodads = nullptr;
            uint32_t doodadCount = 0;
            const uint32_t* mapObjs = nullptr;
            uint32_t mapObjCount = 0;
        };

        ChunkRefs RefsOf(const CMapChunk* self, const bind::SplitArea* split, const uint32_t* mcrfPtr, uint32_t doodadRefs,
                         uint32_t mapObjRefs)
        {
            ChunkRefs refs;
            if (!split)
            {
                if (mcrfPtr)
                    refs = {mcrfPtr, doodadRefs, mcrfPtr + doodadRefs, mapObjRefs};
                return refs;
            }
            const bind::SplitFile& obj0 = split->files[bind::kObj0];
            const std::span<const uint8_t> bytes =
                obj0.buffer ? std::span<const uint8_t>(static_cast<const uint8_t*>(obj0.buffer), obj0.size) : std::span<const uint8_t>();
            bind::SplitChunkParts parts;
            bind::ReadObj0Chunk(bytes, split->chunks->obj0[bind::ChunkIndex(self)], parts);
            if (parts.doodadRefs)
                refs.doodads = parts.doodadRefs, refs.doodadCount = parts.doodadRefCount;
            if (parts.mapObjRefs)
                refs.mapObjs = parts.mapObjRefs, refs.mapObjCount = parts.mapObjRefCount;
            return refs;
        }

        /// The split tiles' refs or names outside their tables already told: once each (tile, kind, ref).
        std::mutex g_toldMutex;
        std::set<std::tuple<int32_t, int32_t, bool, uint32_t>> g_toldOutside;

        bool FirstTold(const CMapArea* area, bool mapObj, uint32_t ref)
        {
            const std::lock_guard lock(g_toldMutex);
            return g_toldOutside.emplace(area->m_index.x, area->m_index.y, mapObj, ref).second;
        }
    }

    bool SplitPlacement(const CMapArea* area, const bind::SplitArea* split, uint32_t ref, bool mapObj, char (&name)[bind::kNameSize])
    {
        const char* kind = mapObj ? "map object" : "doodad";
        const int32_t count = mapObj ? area->m_mapObjDefCount : area->m_doodadDefCount;
        const bool table = mapObj ? area->m_mapObjDef != nullptr : area->m_doodadDef != nullptr;
        const bool record = table && count > 0 && ref < static_cast<uint32_t>(count);
        uint32_t nameId = 0;
        bool byFileDataId = false;
        if (record)
        {
            nameId = mapObj ? area->m_mapObjDef[ref].m_nameId : area->m_doodadDef[ref].m_nameId;
            byFileDataId = mapObj ? (area->m_mapObjDef[ref].m_flags & kMapObjByFileDataId) != 0
                                  : (area->m_doodadDef[ref].m_flags & kDoodadByFileDataId) != 0;
        }

        bool named = record;
        if (record && byFileDataId)
            (void)bind::NameOf(nameId, mapObj ? "wmo" : "m2", name);
        else if (record)
        {
            const uint32_t nameCount = !split ? 0 : mapObj ? split->wmoNameCount : split->m2NameCount;
            const uint32_t namesSize = !split ? 0 : mapObj ? split->wmoNamesSize : split->m2NamesSize;
            const char* names = mapObj ? area->m_wmoFileNames : area->m_m2FileNames;
            const uint32_t* offsets = mapObj ? area->m_wmoFilenamesOffsets : area->m_modelFilenamesOffsets;
            const uint32_t at = names && offsets && nameId < nameCount ? RefAt(offsets, nameId) : namesSize;
            named = at < namesSize;
            if (named)
            {
                const uint32_t room = namesSize - at < kNameChars ? namesSize - at : kNameChars;
                const size_t length = strnlen(names + at, room);
                std::memcpy(name, names + at, length);
                name[length] = '\0';
            }
        }
        if (!named)
        {
            if (FirstTold(area, mapObj, ref))
                wxl::Log::Warn("terrain: tile {},{}: {} {} {}: left out", area->m_index.x, area->m_index.y, kind, ref,
                               record ? "names no entry of its tile's name table" : "is no placement of its tile");
            return false;
        }

        bool firstMiss = false;
        if (!bind::FileThere(name, firstMiss))
        {
            if (firstMiss)
                wxl::Log::Warn("terrain: {} {}: not in the archives, its placements left out", kind, name);
            return false;
        }
        return true;
    }

    // CMapChunk::CreateRefs (thiscall: the chunk in ecx, the area, its MCRF, the doodad and map object ref counts on the stack).
    void __fastcall CMapChunk_CreateRefs(CMapChunk* self, void* /*edx*/, CMapArea* area, uint32_t* mcrfPtr, uint32_t doodadRefs,
                                         uint32_t mapObjRefs)
    {
        const bind::SplitArea* split = bind::SplitOfChunk(self);
        const ChunkRefs refs = RefsOf(self, split, mcrfPtr, doodadRefs, mapObjRefs);
        C3Vector center;
        center.x = kHalfWorld, center.y = kHalfWorld, center.z = 0.0f;
        char splitName[bind::kNameSize];

        // Map objects.
        for (uint32_t i = 0; i < refs.mapObjCount; ++i)
        {
            const uint32_t r = RefAt(refs.mapObjs, i);
            if (split && !SplitPlacement(area, split, r, true, splitName))
                continue;
            SMMapObjDef* record = &area->m_mapObjDef[r];
            char* name = split ? splitName : area->m_wmoFileNames + area->m_wmoFilenamesOffsets[record->m_nameId];
            if (record->m_flags & kDestructible)
            {
                if (record->m_uniqueId == kProxyBuilding && !stock::PlacedMapObjDef(kProxyBuilding) && !HasProxy(kProxyBuilding))
                    MakeProxy(*record, name);
                continue;
            }
            CMapObjDef* def = stock::CreateMapObjDef(name, record, &center, true);
            CMapBaseObjLink* link = def ? stock::AllocBaseObjLink(def) : nullptr;
            if (!link)
                continue;
            link->m_ref = self;
            stock::LinkToTail(&self->m_mapObjDefLinkList, nullptr, link);
        }

        // Doodads, some of a split tile's left waiting by the far plan.
        FarPlan plan(self, area, split, refs.doodads, refs.doodadCount);
        for (uint32_t i = 0; i < refs.doodadCount; ++i)
        {
            if (plan.Waits(i))
                continue;
            const uint32_t r = RefAt(refs.doodads, i);
            if (split && !SplitPlacement(area, split, r, false, splitName))
            {
                plan.Made(i, nullptr, nullptr);
                continue;
            }
            SMDoodadDef* record = &area->m_doodadDef[r];
            const char* name = split ? splitName : area->m_m2FileNames + area->m_modelFilenamesOffsets[record->m_nameId];
            CMapDoodadDef* def = stock::CreateDoodadDef(name, record, &center);
            CMapBaseObjLink* link = def ? stock::AllocBaseObjLink(def) : nullptr;
            if (!link)
            {
                plan.Made(i, nullptr, nullptr);
                continue;
            }
            link->m_ref = self;
            AppendLink(self->m_doodadDefLinkList, link);
            def->m_diffuseLightScale = 1.0f;
            def->m_flags = static_cast<MapObjFlag>(def->m_flags | MAPOBJ_FLAG_EXTERIOR);
            if (def->m_flags & MAPOBJ_FLAG_PREPARED)
                stock::ExtendBounds(def, self);
            plan.Made(i, link, def);
        }
        plan.Finish();
    }
}
