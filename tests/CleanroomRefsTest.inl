// SPDX-License-Identifier: GPL-3.0-or-later
// A chunk's placements made, native and Wow.exe's own CMapChunk::CreateRefs (thiscall, by its address) on the same
// chunk and area with the same stand-ins: each call in order (creations with name, record, centre and cached flag,
// links, hash lookups, bounds, proxies, messages), both link lists and the doodads' light and flags. Hand-made one-file
// chunks first (FarCreate off), then the split tile by name against the same tile in one file through Wow.exe; then
// what the native function does differently, checked on its own. Included by SplitTileTest.cpp, after its helpers.

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapDoodadDef.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <cstdarg>
#include <set>
#include <tuple>
#include <utility>

namespace
{
    namespace cleanroom_refs
    {
        constexpr uint32_t kProxyBuilding = 0x5476ED;

        struct Event
        {
            char kind;
            std::string text;
            std::vector<uint8_t> bytes;
            bool operator==(const Event&) const = default;
        };
        std::vector<Event> g_events;
        CMapObjDef g_objects[64];
        uint32_t g_objectCount = 0;
        CMapDoodadDef g_doodads[64];
        uint32_t g_doodadCount = 0;
        CMapBaseObjLink g_linkPool[256];
        uint32_t g_linkCount = 0;
        std::set<uint32_t> g_hashed;

        template <class... T>
        std::vector<uint8_t> Raw(const T&... values)
        {
            std::vector<uint8_t> out;
            (out.insert(out.end(), reinterpret_cast<const uint8_t*>(&values), reinterpret_cast<const uint8_t*>(&values) + sizeof values), ...);
            return out;
        }

        /// A made placement by its place in the pools (map objects from 0, doodads from 1000), -1 for anything else.
        int32_t Owner(const void* p)
        {
            for (uint32_t i = 0; i < 64; ++i)
                if (p == &g_objects[i])
                    return static_cast<int32_t>(i);
                else if (p == &g_doodads[i])
                    return static_cast<int32_t>(1000 + i);
            return -1;
        }

        CMapObjDef* __cdecl CreateMapObjDef(char* name, SMMapObjDef* def, C3Vector* center, bool cached)
        {
            const uint8_t flag = cached ? 1 : 0;
            g_events.push_back({'O', name, Raw(*def, *center, flag)});
            CMapObjDef* made = &g_objects[g_objectCount++ % 64];
            std::memset(made, 0, sizeof *made);
            return made;
        }
        CMapDoodadDef* __cdecl CreateDoodadDef(const char* name, SMDoodadDef* def, C3Vector* center)
        {
            g_events.push_back({'D', name, Raw(*def, *center)});
            CMapDoodadDef* made = &g_doodads[g_doodadCount++ % 64];
            std::memset(made, 0, sizeof *made);
            made->m_diffuseLightScale = 0.25f;
            // An odd uniqueId: a doodad another chunk made and the client prepared.
            made->m_flags = static_cast<MapObjFlag>((def->m_uniqueId & 1) ? MAPOBJ_FLAG_PREPARED | 0x200 : 0x200);
            return made;
        }
        CMapBaseObjLink* __cdecl AllocLink(CMapBaseObj* owner)
        {
            g_events.push_back({'L', {}, Raw(Owner(owner))});
            CMapBaseObjLink* link = &g_linkPool[g_linkCount++ % 256];
            std::memset(link, 0, sizeof *link);
            link->m_owner = owner;
            return link;
        }
        void __cdecl ExtendBounds(CMapDoodadDef* def, CMapChunk* chunk)
        {
            g_events.push_back({'E', {}, Raw(Owner(def), reinterpret_cast<uintptr_t>(chunk))});
        }
        CMapObjDef* __fastcall HashPtr(void*, void*, uint32_t uniqueId, const void*)
        {
            g_events.push_back({'H', {}, Raw(uniqueId)});
            return g_hashed.count(uniqueId) ? &g_objects[63] : nullptr;
        }
        void __cdecl FindOrCreateProxy(CDestructibleProxy* proxy)
        {
            g_events.push_back({'P', {}, Raw(proxy->m_sphere, proxy->m_uniqueId)});
        }
        int32_t __cdecl SysMsg(int32_t type, uint32_t code, const char* format, ...)
        {
            va_list args;
            va_start(args, format);
            const char* name = va_arg(args, const char*);
            va_end(args);
            g_events.push_back({'M', std::string(format) + "|" + name, Raw(type, code)});
            return 0;
        }

        using List = TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink;

        /// A list's nodes by owner, front to back (-2 for a node not linked to the chunk; -3 when the back links disagree).
        std::vector<int32_t> Walk(const List& list, const CMapChunk* chunk)
        {
            std::vector<int32_t> out;
            const TSLink_CMapBaseObjLink* last = &list.m_terminator;
            for (const CMapBaseObjLink* node = list.m_terminator.m_next; node && !(reinterpret_cast<uintptr_t>(node) & 1);)
            {
                const auto* link = reinterpret_cast<const TSLink_CMapBaseObjLink*>(reinterpret_cast<const uint8_t*>(node) + list.m_linkoffset);
                out.push_back(node->m_ref == chunk ? Owner(node->m_owner) : -2);
                if (link->m_prevLink != last)
                    out.push_back(-3);
                last = link;
                node = link->m_next;
            }
            if (list.m_terminator.m_prevLink != last)
                out.push_back(-3);
            return out;
        }

        struct Outcome
        {
            std::vector<Event> events;
            std::vector<int32_t> mapObjLinks, doodadLinks;
            std::vector<std::vector<uint8_t>> doodads;   // light scale and flags of each doodad made
            bool operator==(const Outcome&) const = default;
            size_t Count(char kind) const
            {
                return static_cast<size_t>(std::count_if(events.begin(), events.end(), [&](const Event& e) { return e.kind == kind; }));
            }
        };

        /// Chunk i of an area as Create has it before its refs: its parent link and both link lists empty.
        CMapChunk& Fresh(CMapArea* area, uint32_t i)
        {
            static CMapChunk chunk;
            static CMapBaseObjLink parent;
            std::memset(&chunk, 0, sizeof chunk);
            std::memset(&parent, 0, sizeof parent);
            parent.m_ref = area;
            chunk.m_parentLinkList.m_terminator.m_next = &parent;
            chunk.m_aIndex = {static_cast<int32_t>(i % 16), static_cast<int32_t>(i / 16)};
            for (auto* list : {&chunk.m_doodadDefLinkList, &chunk.m_mapObjDefLinkList})
            {
                list->m_linkoffset = offsetof(CMapBaseObjLink, m_refLink);
                list->m_terminator.m_prevLink = &list->m_terminator;
                list->m_terminator.m_next = reinterpret_cast<CMapBaseObjLink*>(reinterpret_cast<uintptr_t>(&list->m_terminator) | 1);
            }
            return chunk;
        }

        Outcome Take(ChunkRefs refs, CMapChunk& chunk, CMapArea* area, uint32_t* mcrf, uint32_t doodadRefs, uint32_t mapObjRefs)
        {
            g_events.clear();
            g_objectCount = g_doodadCount = g_linkCount = 0;
            refs(&chunk, nullptr, area, mcrf, doodadRefs, mapObjRefs);
            Outcome o;
            o.events = g_events;
            o.mapObjLinks = Walk(chunk.m_mapObjDefLinkList, &chunk);
            o.doodadLinks = Walk(chunk.m_doodadDefLinkList, &chunk);
            for (uint32_t i = 0; i < g_doodadCount && i < 64; ++i)
                o.doodads.push_back(Raw(g_doodads[i].m_diffuseLightScale, g_doodads[i].m_flags));
            return o;
        }

        // --- a hand-made one-file tile ---

        struct OneFileTile
        {
            std::string wmoNames, m2Names;
            std::vector<uint32_t> wmoOffsets, m2Offsets;
            std::vector<SMMapObjDef> mapObjs;
            std::vector<SMDoodadDef> doodads;
            CMapArea area{};
        };

        void AddName(std::string& names, std::vector<uint32_t>& offsets, const char* name)
        {
            offsets.push_back(static_cast<uint32_t>(names.size()));
            names += name;
            names += '\0';
        }

        SMMapObjDef MapObj(uint32_t nameId, uint32_t uniqueId, uint16_t flags, float size)
        {
            SMMapObjDef d{};
            d.m_nameId = nameId;
            d.m_uniqueId = uniqueId;
            d.m_position = {1000.0f + uniqueId % 97, 20.0f, 3000.0f};
            d.m_extents.b = {950.25f, 10.5f, 2950.75f};
            d.m_extents.t = {d.m_extents.b.x + size, d.m_extents.b.y + size * 0.5f, d.m_extents.b.z + size * 0.75f};
            d.m_flags = flags;
            return d;
        }

        OneFileTile& Tile()
        {
            static OneFileTile t;
            if (!t.mapObjs.empty())
                return t;
            AddName(t.wmoNames, t.wmoOffsets, "World\\wmo\\Test\\Keep.wmo");
            AddName(t.wmoNames, t.wmoOffsets, "World\\wmo\\Test\\Tower.wmo");
            AddName(t.m2Names, t.m2Offsets, "World\\Test\\Tree.m2");
            AddName(t.m2Names, t.m2Offsets, "World\\Test\\Rock.m2");
            t.mapObjs = {MapObj(0, 10, 0x0, 120.0f), MapObj(1, kProxyBuilding, 0x1, 80.0f), MapObj(0, 77, 0x1, 60.0f),
                         MapObj(1, kProxyBuilding, 0x1, 0.0f), MapObj(1, 11, 0x2, 40.0f)};
            for (uint32_t i = 0; i < 4; ++i)
            {
                SMDoodadDef d{};
                d.m_nameId = i % 2;
                d.m_uniqueId = 20 + i;
                d.m_position = {500.0f + i, 600.0f - i, 7.5f * i};
                d.m_scale = static_cast<uint16_t>(1024 + i);
                t.doodads.push_back(d);
            }
            t.area.m_index = {12, 34};
            t.area.m_mapObjDef = t.mapObjs.data();
            t.area.m_mapObjDefCount = static_cast<int32_t>(t.mapObjs.size());
            t.area.m_doodadDef = t.doodads.data();
            t.area.m_doodadDefCount = static_cast<int32_t>(t.doodads.size());
            t.area.m_wmoFileNames = t.wmoNames.data();
            t.area.m_m2FileNames = t.m2Names.data();
            t.area.m_wmoFilenamesOffsets = t.wmoOffsets.data();
            t.area.m_modelFilenamesOffsets = t.m2Offsets.data();
            return t;
        }

        /// The one-file chunk through both: `refs` holds `doodads` doodad refs then the map object refs.
        std::pair<Outcome, Outcome> Both(std::vector<uint32_t> refs, uint32_t doodads)
        {
            CMapArea* area = &Tile().area;
            const uint32_t mapObjs = static_cast<uint32_t>(refs.size()) - doodads;
            const Outcome a = Take(StockRefs(), Fresh(area, 5), area, refs.data(), doodads, mapObjs);
            const Outcome b = Take(&native::CMapChunk_CreateRefs, Fresh(area, 5), area, refs.data(), doodads, mapObjs);
            return {a, b};
        }

        void OneFileChunks()
        {
            auto [a, b] = Both({}, 0);
            Check(a.events.empty() && a == b, "native, a chunk without refs: no call to the client, as Wow.exe");

            const std::vector<uint32_t> refs = {0, 1, 2, 3, 1, 0, 1, 2, 3, 4};
            g_hashed.clear();
            std::tie(a, b) = Both(refs, 5);
            Check(a.Count('O') == 2 && a.Count('D') == 5 && a.Count('P') == 2 && a.Count('M') == 1,
                  "stock, a one-file chunk: 2 map objects, 5 doodads, 2 proxies (one of a flat box, told)");
            Check(a == b, "native, a one-file chunk: Wow.exe's calls in order, links, proxies, message, doodads' light and flags");

            g_hashed = {kProxyBuilding};
            std::tie(a, b) = Both(refs, 5);
            Check(a.Count('P') == 0 && a == b, "native, the destructible building already placed (hash): no proxy, as Wow.exe");
            g_hashed.clear();

            auto& proxies = *reinterpret_cast<TSExplicitList_CDestructibleProxy_4*>(off::CMap::s_destructibleProxyList);
            const TSExplicitList_CDestructibleProxy_4 saved = proxies;
            static CDestructibleProxy node{};
            node.m_uniqueId = kProxyBuilding;
            proxies.m_linkoffset = offsetof(CDestructibleProxy, m_link);
            proxies.m_terminator.m_prevLink = &node.m_link;
            proxies.m_terminator.m_next = &node;
            node.m_link.m_prevLink = &proxies.m_terminator;
            node.m_link.m_next = reinterpret_cast<CDestructibleProxy*>(reinterpret_cast<uintptr_t>(&proxies.m_terminator) | 1);
            std::tie(a, b) = Both(refs, 5);
            proxies = saved;
            Check(a.Count('P') == 0 && a == b, "native, the destructible building already a proxy: no proxy, as Wow.exe");
        }

        // --- the split tile by name against the same tile in one file ---

        void ProcessChunk(CMapChunk& chunk, CMapArea* area, uint32_t i, ChunkChunks chunks)
        {
            chunk.m_chunkInfoBeginPtr = static_cast<uint8_t*>(area->m_fileBuffer) + area->m_chunkInfo[i].m_offset;
            chunks(&chunk, nullptr, true);
        }

        Outcome ChunkOf(CMapArea* area, uint32_t i, ChunkChunks chunks, ChunkRefs refs)
        {
            CMapChunk& chunk = Fresh(area, i);
            ProcessChunk(chunk, area, i, chunks);
            return Take(refs, chunk, area, reinterpret_cast<uint32_t*>(chunk.m_mcrfPtr), chunk.m_header->m_nDoodadRefs,
                        chunk.m_header->m_nMapObjRefs);
        }

        void SplitAgainstClient()
        {
            stock::Unstub(off::CMapArea::AsyncCallback);
            CMapArea* reference = NewArea(10, 10);
            reinterpret_cast<void(__fastcall*)(CMapArea*, void*, const char*)>(off::CMapArea::Load)(reference, nullptr,
                                                                                                   "World\\Maps\\Split\\Split_10_10.adt");
            fake::Drain();
            stock::Stub(off::CMapArea::AsyncCallback, reinterpret_cast<const void*>(&native::CMapArea_AsyncCallback));
            CMapArea* named = LoadNative(20, 20);

            int differ = -1;
            size_t made = 0;
            for (uint32_t i = 0; i < 256; ++i)
            {
                const Outcome a = ChunkOf(reference, i, StockChunks(), StockRefs());
                const Outcome b = ChunkOf(named, i, &native::CMapChunk_ProcessIffChunks, &native::CMapChunk_CreateRefs);
                made += a.events.size();
                if (differ < 0 && !(a == b))
                    differ = static_cast<int>(i);
            }
            std::printf("     first chunk whose calls differ: %d\n", differ);
            Check(made > 0 && differ < 0,
                  "native, split tile by name: every chunk's calls, links and doodads as Wow.exe gives for the same tile in one file");

            // Ours only: refs past the tile's tables left out, the other kind still made.
            bind::SplitArea* split = bind::FindSplit(named);
            size_t objects = 0, doodads = 0;
            const uint32_t wmoNames = split->wmoNameCount;
            split->wmoNameCount = 0;
            for (uint32_t i = 0; i < 256; ++i)
            {
                const Outcome o = ChunkOf(named, i, &native::CMapChunk_ProcessIffChunks, &native::CMapChunk_CreateRefs);
                objects += o.Count('O'), doodads += o.Count('D');
            }
            split->wmoNameCount = wmoNames;
            Check(objects == 0 && doodads > 0, "native, split: map objects naming no MWID entry left out, the doodads made");

            const int32_t doodadCount = named->m_doodadDefCount;
            named->m_doodadDefCount = 0;
            objects = doodads = 0;
            for (uint32_t i = 0; i < 256; ++i)
            {
                const Outcome o = ChunkOf(named, i, &native::CMapChunk_ProcessIffChunks, &native::CMapChunk_CreateRefs);
                objects += o.Count('O'), doodads += o.Count('D');
            }
            named->m_doodadDefCount = doodadCount;
            Check(doodads == 0 && objects > 0, "native, split: doodad refs past MDDF left out, the map objects made");
        }

        void Swap(uintptr_t at, const void* with)
        {
            stock::Unstub(at);
            stock::Stub(at, with);
        }
    }

    void CleanroomRefs()
    {
        using namespace cleanroom_refs;
        const uintptr_t linkToTail =
            off::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail;
        native::g_far.create = false;
        // The harness's stand-ins swapped for recording ones; the client's own tail link links for real.
        Swap(off::CMap::CreateMapObjDef_7BF460, reinterpret_cast<const void*>(&cleanroom_refs::CreateMapObjDef));
        Swap(off::CMap::CreateDoodadDef_7BECD0, reinterpret_cast<const void*>(&cleanroom_refs::CreateDoodadDef));
        Swap(off::CMap::AllocBaseObjLink, reinterpret_cast<const void*>(&cleanroom_refs::AllocLink));
        stock::Unstub(linkToTail);
        stock::Stub(off::CMapDoodadDef::ExtendBounds, reinterpret_cast<const void*>(&cleanroom_refs::ExtendBounds));
        stock::Stub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, reinterpret_cast<const void*>(&HashPtr));
        stock::Stub(off::World::FindOrCreateDestructibleProxy, reinterpret_cast<const void*>(&FindOrCreateProxy));
        stock::Stub(off::SysMsgPrintf, reinterpret_cast<const void*>(&SysMsg));

        OneFileChunks();
        SplitAgainstClient();

        stock::Unstub(off::SysMsgPrintf);
        stock::Unstub(off::World::FindOrCreateDestructibleProxy);
        stock::Unstub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr);
        stock::Unstub(off::CMapDoodadDef::ExtendBounds);
        stock::Stub(linkToTail, reinterpret_cast<const void*>(&harness::LinkToTail));
        Swap(off::CMap::AllocBaseObjLink, reinterpret_cast<const void*>(&harness::AllocLink));
        Swap(off::CMap::CreateDoodadDef_7BECD0, reinterpret_cast<const void*>(&harness::CreateDoodadDef));
        Swap(off::CMap::CreateMapObjDef_7BF460, reinterpret_cast<const void*>(&harness::CreateMapObjDef));
    }
}
