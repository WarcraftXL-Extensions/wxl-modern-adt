// SPDX-License-Identifier: GPL-3.0-or-later
// The far doodads' pass: waiting refs made by the client's own steps as they come in reach, linked in file order;
// the made ones' models checked against their far bounds; the map's tally.

#include "native/FarCreate.hpp"

#include "bind/FileNames.hpp"
#include "native/FarState.hpp"
#include "native/Natives.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapDoodadDef.hpp"
#include "wxl/offsets/FrameTime.hpp"
#include "wxl/offsets/TSHashTable.hpp"

#include <cstdio>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            inline const auto CMap_CreateDoodadDef = reinterpret_cast<CMapDoodadDef *(__cdecl*)(const char *, SMDoodadDef *, C3Vector *)>(off::CMap::CreateDoodadDef_7BECD0);
            inline const auto CMap_AllocBaseObjLink = reinterpret_cast<CMapBaseObjLink *(__cdecl*)(CMapBaseObj *)>(off::CMap::AllocBaseObjLink);
            inline const auto CMapDoodadDef_ExtendBounds = reinterpret_cast<void(__cdecl*)(CMapDoodadDef *, CMapBaseObj *)>(off::CMapDoodadDef::ExtendBounds);
            inline const auto CMap_FreeBaseObjLink = reinterpret_cast<void(__cdecl*)(CMapBaseObjLink *)>(off::CMap::FreeBaseObjLink);
            inline const auto CMapDoodadDef_Purge = reinterpret_cast<void(__cdecl*)(CMapDoodadDef *)>(off::CMapDoodadDef::Purge);
            inline auto& FrameTime_s_tickTimeSec = *reinterpret_cast<float*>(off::FrameTime::s_tickTimeSec);
            inline const auto DoodadDefHash_Ptr = reinterpret_cast<CMapDoodadDef *(__fastcall*)(TSHashTable_CMapDoodadDef_HASHKEY_DWORD*, void*, uint32_t, const HASHKEY_DWORD &)>(off::TSHashTable_CMapDoodadDef_HASHKEY_DWORD::Ptr);
            inline auto& CMap_doodadDefHash = *reinterpret_cast<TSHashTable_CMapDoodadDef_HASHKEY_DWORD*>(off::CMap::doodadDefHash);
            inline auto& CMap_bPreload = *reinterpret_cast<int32_t*>(off::CMap::bPreload);
            inline char* const CMap_mapName = reinterpret_cast<char*>(off::CMap::mapName);
        }

        constexpr uint32_t kChecksPerFrame = 512;
        constexpr uint32_t kChecksLoading = 1u << 20;

        using List = TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink;
        using Link = TSLink_CMapBaseObjLink;

        Link* LinkOf(List* list, CMapBaseObjLink* node)
        {
            return node ? reinterpret_cast<Link*>(reinterpret_cast<uint8_t*>(node) + list->m_linkoffset) : &list->m_terminator;
        }

        /// TSList::LinkNode before `existing` (the list's end when null), as the client's own list code links.
        void LinkBefore(List* list, CMapBaseObjLink* node, CMapBaseObjLink* existing)
        {
            Link* link = LinkOf(list, node);
            if (link->m_prevLink)
            {
                // Unlink: the next link's back pointer, then the previous link's forward pointer.
                uintptr_t next = reinterpret_cast<uintptr_t>(link->m_next);
                Link* nextLink = (next & 1) || !next
                                     ? reinterpret_cast<Link*>(next & ~static_cast<uintptr_t>(1))
                                     : reinterpret_cast<Link*>(next + (reinterpret_cast<uint8_t*>(link) - reinterpret_cast<uint8_t*>(link->m_prevLink->m_next)));
                nextLink->m_prevLink = link->m_prevLink;
                link->m_prevLink->m_next = link->m_next;
            }
            Link* at = LinkOf(list, existing);
            link->m_prevLink = at->m_prevLink;
            link->m_next = at->m_prevLink->m_next;
            at->m_prevLink->m_next = node;
            at->m_prevLink = link;
        }

        struct Hooks final : distance::PassHooks
        {
            void ChunkBox(const distance::ChunkList& list, float (&box)[6]) override
            {
                far_state::BoxOf(static_cast<const CMapChunk*>(list.chunk), box);
            }

            uint64_t Model(const distance::ChunkList& list, uint32_t position) override
            {
                return FarModelKey(static_cast<const CMapArea*>(list.area), list.refs[position]);
            }

            void* Make(distance::ChunkList& list, uint32_t position) override
            {
                auto* chunk = static_cast<CMapChunk*>(list.chunk);
                auto* area = static_cast<CMapArea*>(list.area);
                const bind::SplitArea* split = bind::FindSplit(area);
                const uint32_t ref = list.refs[position];
                char name[bind::kNameSize];
                if (!split || !SplitPlacement(area, split, ref, false, name))
                    return nullptr;
                C3Vector center;
                center.x = 17066.666f, center.y = 17066.666f, center.z = 0.0f;
                SMDoodadDef* record = &area->m_doodadDef[ref];
                CMapDoodadDef* def = stock::CMap_CreateDoodadDef(name, record, &center);
                CMapBaseObjLink* link = stock::CMap_AllocBaseObjLink(def);
                link->m_ref = chunk;
                LinkBefore(&chunk->m_doodadDefLinkList, link, static_cast<CMapBaseObjLink*>(list.NextLinkAfter(position)));
                // As CreateRefs, but a def another chunk made and the client prepared keeps its light (the client set it
                // then, once).
                const bool prepared = (def->m_flags & MAPOBJ_FLAG_PREPARED) != 0;
                if (!prepared)
                    def->m_diffuseLightScale = 1.0f;
                def->m_flags = static_cast<MapObjFlag>(def->m_flags | MAPOBJ_FLAG_EXTERIOR);
                if (prepared)
                    stock::CMapDoodadDef_ExtendBounds(def, chunk);
                far_state::Get().guard.Made(FarModelKey(area, ref), record->m_uniqueId, list.level[position], true);
                return link;
            }

            /// As CMapChunk::Purge frees each of its doodad links: the link, then the doodad unless flagged 0x200 (the
            /// client's Purge frees it only when nothing else links it).
            bool Free(distance::ChunkList& list, uint32_t position) override
            {
                auto* link = static_cast<CMapBaseObjLink*>(list.links[position]);
                auto* def = link ? static_cast<CMapDoodadDef*>(link->m_owner) : nullptr;
                if (!def)
                    return false;
                stock::CMap_FreeBaseObjLink(link);
                if (!(def->m_flags & 0x200))
                    stock::CMapDoodadDef_Purge(def);
                return true;
            }
        };

        void TellModel(uint64_t model)
        {
            char name[bind::kNameSize];
            const far_state::State& s = far_state::Get();
            const bool byId = !(model >> 63) && bind::NameOf(static_cast<uint32_t>(model), "m2", name);
            if (!byId)
            {
                const auto at = s.names.find(model);
                if (at != s.names.end())
                    std::snprintf(name, sizeof name, "%s", at->second.c_str());
                else
                    std::snprintf(name, sizeof name, "model %llx", static_cast<unsigned long long>(model));
            }
            wxl::Log::Warn("distance detail: {}: its loaded box passes its far box by more than a tenth: its doodads made "
                           "at once from now on", name);
        }
    }

    void FarPass()
    {
        if (!g_far.create)
            return;
        far_state::State& s = far_state::Get();
        const bool loading = stock::CMap_bPreload != 0;
        if (s.registry.Size())
        {
            Hooks hooks;
            distance::Pass(s.registry, far_state::CurrentView(), far_state::Rules(), g_far.perFrame, loading, s.guard, hooks, s.counters);
            if (g_far.free && !loading)
                distance::FreePass(s.registry, far_state::CurrentView(), far_state::Rules(), stock::FrameTime_s_tickTimeSec, g_far.perFrame,
                                   s.guard, hooks, s.counters);
        }
        if (s.guard.Pending())
        {
            auto level = [](uint32_t uniqueId) {
                HASHKEY_DWORD key = {0};
                const CMapDoodadDef* def = stock::DoodadDefHash_Ptr(&stock::CMap_doodadDefHash, nullptr, uniqueId, key);
                if (!def)
                    return -2;
                return (def->m_flags & MAPOBJ_FLAG_PREPARED) ? static_cast<int>(def->m_fadeLevel) : -1;
            };
            s.guard.Check(loading ? kChecksLoading : kChecksPerFrame, level, TellModel, s.counters);
        }
    }

    void FarChunkPurged(CMapChunk* chunk)
    {
        far_state::State& s = far_state::Get();
        if (s.registry.Size())
            s.registry.Forget(chunk, s.counters);
    }

    void FarMapEnd()
    {
        far_state::State& s = far_state::Get();
        const distance::Counters& c = s.counters;
        if (c.tiles)
        {
            const double mb = static_cast<double>(c.waitingPeak) * (sizeof(CMapDoodadDef) + sizeof(CM2Model)) / (1024.0 * 1024.0);
            wxl::Log::Info("distance detail: {}: {} doodad refs on {} tiles: {} made with their chunk, {} waited ({} made later, {} of "
                           "them at the loading screen, {} freed again once far behind); at most {} waiting at once (~{:.1f} MB of "
                           "placements not made); {} made late inside their distance, {} made at once for {} models whose far bounds "
                           "misjudge them; {} without a far record; far tables {} KB at the peak",
                           stock::CMap_mapName, c.refs, c.tiles, c.atOnce, c.deferred, c.promoted, c.promotedLoading, c.freed, c.waitingPeak,
                           mb, c.late, c.byGuard, c.guardModels, c.withoutFar, s.tableBytesPeak / 1024);
        }
        s.registry.Clear(s.counters);
        s.guard.Clear();
        s.counters = {};
        s.names.clear();
        s.problemLines = 0;
        s.told = false;
        s.tableBytesPeak = s.tableBytes;
    }

    const distance::Counters& FarCounters() { return far_state::Get().counters; }
}
