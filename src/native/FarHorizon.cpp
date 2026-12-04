// SPDX-License-Identifier: GPL-3.0-or-later
// Far map objects on the horizon: the map's index, each frame's listing, their defs' lifetimes.

#include "native/FarHorizon.hpp"

#include "bind/FileCheck.hpp"
#include "bind/FileNames.hpp"
#include "bind/LowDetail.hpp"
#include "bind/TileTable.hpp"
#include "far/Horizon.hpp"
#include "native/Natives.hpp"

#include "wxl/Log.hpp"
#include "wxl/Scene.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CWorldOcclusion.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/FrameTime.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            inline const auto SFileOpenFile = reinterpret_cast<int32_t(__stdcall*)(const char*, SFileImpl**)>(off::SFileOpenFile);
            inline const auto SFileGetFileSize = reinterpret_cast<uint32_t(__stdcall*)(SFileImpl*, uint32_t*)>(off::SFileGetFileSize);
            inline const auto SFileReadFile = reinterpret_cast<int32_t(__stdcall*)(SFileImpl*, void*, uint32_t, uint32_t*, SOVERLAPPED*, uint32_t)>(off::SFileReadFile);
            inline const auto SFileCloseFile = reinterpret_cast<int32_t(__stdcall*)(SFileImpl*)>(off::SFileCloseFile);
            inline const auto PurgeMapObjDef = reinterpret_cast<void(__cdecl*)(CMapObjDef*)>(off::CMap::PurgeMapObjDef);
            inline const auto AddHorizonMapObjDef = reinterpret_cast<void(__cdecl*)(CMapObjDef*)>(off::CWorldScene::AddHorizonMapObjDef);
            inline const auto FrustumCull = reinterpret_cast<int32_t(__cdecl*)(const CAaBox*)>(off::CWorldScene::FrustumCull);
            inline const auto QueryVolumes = reinterpret_cast<uint32_t(__cdecl*)(const CAaSphere*)>(off::CWorldOcclusion::QueryVolumes);
            inline const auto QueryBuffer = reinterpret_cast<uint32_t(__cdecl*)(const CAaBox*, uint32_t)>(off::CWorldOcclusion::QueryBuffer_78FDC0);
            inline const auto UpdateBuffer = reinterpret_cast<off::CWorldOcclusion::UpdateBufferFn>(off::CWorldOcclusion::UpdateBuffer);
            inline char* const mapPath = reinterpret_cast<char*>(off::CMap::mapPath);
            inline char* const mapName = reinterpret_cast<char*>(off::CMap::mapName);
        }

        constexpr size_t kHorizonListOffset = 0x2080;   ///< CSortTable::m_horizonMapObjList
        static_assert(offsetof(CSortTable, m_horizonMapObjList) == kHorizonListOffset);
        constexpr float kReleaseAfter = 10.0f;     ///< seconds off the horizon before a def goes
        constexpr uint32_t kHiddenByBuffer = 2;    ///< QueryBuffer: behind the occlusion line
        constexpr uint32_t kAreaQuery = 0x28;      ///< QueryBuffer's flags for horizon areas (no near-plane rejection)

        struct Slot
        {
            CMapObjDef* def = nullptr;
            float unseen = 0.0f;
        };

        struct State
        {
            bool built = false;
            distance::HorizonIndex index;
            distance::OccHeights occ;
            std::vector<Slot> slots;
            std::vector<uint8_t> listed, excluded;
            std::unordered_set<uint32_t> lowDetail;
            std::unordered_set<std::string> toldRoots;
            bool boundTold = false;
            HorizonTally tally;
        };
        State g_state;
        const wxl::Service<wxl::Scene> g_scene;

        bool ReadWhole(const char* name, std::vector<uint8_t>& out)
        {
            SFileImpl* file = nullptr;
            if (!stock::SFileOpenFile(name, &file) || !file)
                return false;
            out.resize(stock::SFileGetFileSize(file, nullptr));
            const bool read = out.empty() || stock::SFileReadFile(file, out.data(), static_cast<uint32_t>(out.size()), nullptr, nullptr, 0);
            stock::SFileCloseFile(file);
            return read;
        }

        void Release(Slot& slot)
        {
            if (!slot.def)
                return;
            --slot.def->m_refCount;
            stock::PurgeMapObjDef(slot.def);
            slot = {};
            ++g_state.tally.released;
        }

        /// The occlusion file: the map's own name beside its .wdl, else the FileDataID its WDT gives (MPHD's second word).
        bool ReadOcc(std::string& name)
        {
            std::vector<uint8_t> bytes;
            char path[bind::kNameSize];
            std::snprintf(path, sizeof path, "%s\\%s_occ.wdt", stock::mapPath, stock::mapName);
            if (!ReadWhole(path, bytes))
            {
                const uint32_t id = reinterpret_cast<const uint32_t*>(::wxl::offsets::CMap::header)[2];
                if (!id || !bind::NameOf(id, "wdt", path) || !ReadWhole(path, bytes))
                    return false;
            }
            name = path;
            return g_state.occ.Read(bytes);
        }

        /// Whether a made def's root has map object LOD levels (MOHD flag 0x10 and more than one level).
        bool HasLevels(const CMapObj* root)
        {
            const auto* header = reinterpret_cast<const uint8_t*>(root->m_header);
            if (!header)
                return false;
            uint16_t flags, levels;
            std::memcpy(&flags, header + 0x3C, 2);
            std::memcpy(&levels, header + 0x3E, 2);
            return (flags & 0x10) && levels > 1;
        }

        /// The groups the horizon list holds now (each def counted by its root's group count).
        uint32_t ListedGroups()
        {
            struct Link { void* prev; uintptr_t next; };
            // The list CWorldScene::AddHorizonMapObjDef links into (Wow.exe 0x00792F80: ecx = 0x00CDB0C8).
            const auto* list = reinterpret_cast<const uint8_t*>(::wxl::offsets::CWorldScene::sortTable) + kHorizonListOffset;
            int32_t offset;
            std::memcpy(&offset, list, 4);
            uint32_t groups = 0;
            uintptr_t node = reinterpret_cast<const Link*>(list + 4)->next;
            for (int guard = 0; node && !(node & 1) && guard < 65536; ++guard)
            {
                const auto* def = reinterpret_cast<const CMapObjDef*>(node);
                groups += def->m_owner ? static_cast<uint32_t>(def->m_owner->m_groupInfoCount) : 0;
                node = reinterpret_cast<const Link*>(node + offset)->next;
            }
            return groups;
        }
    }

    void NoteLowDetailPlacement(uint32_t uniqueId)
    {
        if (g_horizon.on)
            g_state.lowDetail.insert(uniqueId);
    }

    void HorizonPrepare()
    {
        if (!g_horizon.on || g_state.built || !stock::mapName[0])
            return;
        State& s = g_state;
        s.built = true;
        const auto* info = reinterpret_cast<const uint32_t*>(::wxl::offsets::CMap::m_areaInfo);
        std::vector<uint8_t> bytes;
        for (uint32_t y = 0; y < 64; ++y)
            for (uint32_t x = 0; x < 64; ++x)
            {
                if (!(info[2 * (64 * y + x)] & 1))
                    continue;
                char root[bind::kNameSize], names[2][bind::kNameSize];
                bind::TileRootName(x, y, stock::mapPath, stock::mapName, root);
                const uint32_t n = bind::TilePartNames(x, y, root, bind::TileFile::Obj1, names);
                for (uint32_t i = 0; i < n; ++i)
                    if (ReadWhole(names[i], bytes))
                    {
                        s.index.AddTile(static_cast<uint16_t>(x), static_cast<uint16_t>(y), distance::ReadFarSet(bytes), s.lowDetail);
                        ++s.tally.tiles;
                        break;
                    }
            }
        const size_t count = s.index.Objects().size();
        s.slots.assign(count, {});
        s.listed.assign(count, 0);
        s.excluded.assign(count, 0);
        std::string occName;
        const bool occ = g_horizon.occlusion && ReadOcc(occName);
        s.tally.objects = static_cast<uint32_t>(count);
        s.tally.repeated = s.index.repeated;
        s.tally.lowDetail = s.index.lowDetail;
        s.tally.occTiles = occ ? s.occ.Tiles() : 0;
        wxl::Log::Info("distance detail: horizon: {} far map objects from {} tiles ({} placed by the low-detail file, {} repeated "
                       "across tiles); occlusion heights {}", count, s.tally.tiles, s.index.lowDetail, s.index.repeated,
                       occ ? occName + " (" + std::to_string(s.occ.Tiles()) + " tiles)" : std::string("none"));
    }

    void HorizonCull(const C3Vector* camera)
    {
        State& s = g_state;
        if (!g_horizon.on || !s.built || s.index.Objects().empty())
            return;
        const float farClip = *reinterpret_cast<const float*>(::wxl::offsets::World::s_farClip);
        const float scale = *reinterpret_cast<const float*>(::wxl::offsets::World::s_horizonFarClipScale);
        const float dt = *reinterpret_cast<const float*>(::wxl::offsets::FrameTime::s_tickTimeSec);
        const float eye[3] = {camera->x, camera->y, camera->z};
        distance::Rules rules;
        rules.horizonRatio = g_horizon.ratio;
        const auto objects = s.index.Objects();
        const std::vector<distance::Candidate> chosen =
            distance::SelectHorizon(objects, eye, farClip, scale * farClip, rules, s.listed, g_horizon.max, s.excluded);

        // Defs for the chosen ones; the others released after a while off the horizon.
        for (Slot& slot : s.slots)
            slot.unseen += dt;
        for (const distance::Candidate& c : chosen)
        {
            Slot& slot = s.slots[c.index];
            slot.unseen = 0.0f;
            if (slot.def)
                continue;
            const distance::FarObject& o = objects[c.index];
            char name[bind::kNameSize];
            bool firstMiss = false;
            if (!(o.record.flags & 0x8) || !bind::NameOf(o.record.nameId, "wmo", name) || !bind::FileThere(name, firstMiss))
            {
                s.excluded[c.index] = 1, ++s.tally.unnamed;
                continue;
            }
            C3Vector center;
            center.x = 17066.666f, center.y = 17066.666f, center.z = 0.0f;
            slot.def = CMap_CreateFarMapObjDef(name, reinterpret_cast<const bind::FarMapObjectDef*>(&o.record),
                                               reinterpret_cast<const bind::FarMapObjectBounds*>(&o.bounds), &center, false);
            if (slot.def)
                ++slot.def->m_refCount, ++s.tally.made;
        }
        for (size_t i = 0; i < s.slots.size(); ++i)
            if (s.slots[i].def && s.slots[i].unseen > kReleaseAfter)
                Release(s.slots[i]);

        // Nearest first: the occlusion line raised by every tile wholly in front, then each tested and listed.
        struct TileAt { float farthest; uint32_t x, y; };
        std::vector<TileAt> tiles;
        if (s.occ.Tiles())
            for (uint32_t y = 0; y < 64; ++y)
                for (uint32_t x = 0; x < 64; ++x)
                {
                    float nearest, farthest;
                    distance::TileReach(x, y, eye, nearest, farthest);
                    if (nearest <= scale * farClip && s.occ.Tile(x, y))
                        tiles.push_back({farthest, x, y});
                }
        std::sort(tiles.begin(), tiles.end(), [](const TileAt& a, const TileAt& b) { return a.farthest < b.farthest; });
        size_t raised = 0;
        // The groups the horizon draw holds in a frame, as the scene has it: the client's own until the extension that draws
        // the list says otherwise (0: no bound).
        const uint32_t bound = g_scene ? g_scene->HorizonBudget() : WXL_SCENE_HORIZON_CLIENT_GROUPS;
        uint32_t groups = ListedGroups(), listed = 0, hidden = 0, overBound = 0;
        for (const distance::Candidate& c : chosen)
        {
            Slot& slot = s.slots[c.index];
            if (!slot.def || !slot.def->m_owner || !slot.def->m_owner->m_isGroupLoaded)
                continue;
            if (!HasLevels(slot.def->m_owner))
            {
                char name[bind::kNameSize];
                const std::string root = bind::NameOf(objects[c.index].record.nameId, "wmo", name) ? name : std::to_string(objects[c.index].record.nameId);
                if (s.toldRoots.insert(root).second && s.toldRoots.size() <= 8)
                    wxl::Log::Info("distance detail: horizon: map object {} has no LOD levels: left off the horizon", root);
                s.excluded[c.index] = 1, ++s.tally.withoutLevels;
                Release(slot);
                continue;
            }
            for (; raised < tiles.size() && tiles[raised].farthest < c.distance; ++raised)
            {
                float ridge[17][3];
                distance::Ridge(s.occ.Tile(tiles[raised].x, tiles[raised].y), tiles[raised].x, tiles[raised].y, eye, ridge);
                stock::UpdateBuffer(&ridge[0][0], 9, 0);
                stock::UpdateBuffer(&ridge[8][0], 9, 0);
            }
            CMapObjDef* def = slot.def;
            if (stock::FrustumCull(&def->m_bbox) || stock::QueryVolumes(&def->m_sphere))
                continue;
            if (stock::QueryBuffer(&def->m_bbox, kAreaQuery) == kHiddenByBuffer)
            {
                ++hidden;
                continue;
            }
            const uint32_t need = static_cast<uint32_t>(def->m_owner->m_groupInfoCount);
            if (bound && groups + need > bound)
            {
                ++overBound;
                continue;
            }
            groups += need;
            stock::AddHorizonMapObjDef(def);
            ++listed;
        }
        if (overBound && !s.boundTold)
        {
            wxl::Log::Warn("distance detail: the horizon holds at most {} map object groups{}: far map objects past it left out", bound,
                           bound == WXL_SCENE_HORIZON_CLIENT_GROUPS ? " (the client's own draw: no map object extension says otherwise)" : "");
            s.boundTold = true;
        }
        HorizonTally& t = s.tally;
        ++t.frames;
        t.listedLast = listed, t.hiddenLast = hidden, t.boundLast = overBound;
        t.listedPeak = std::max(t.listedPeak, listed), t.hiddenPeak = std::max(t.hiddenPeak, hidden);
        t.hidden += hidden, t.bound += overBound;
    }

    void HorizonMapEnd()
    {
        State& s = g_state;
        if (s.built && s.tally.objects)
            wxl::Log::Info("distance detail: {}: horizon: {} far map objects, {} defs made, at most {} listed in a frame, at most {} hidden "
                           "behind the occlusion line, {} left out by the group bound (frames x objects), {} roots without LOD levels",
                           stock::mapName, s.tally.objects, s.tally.made, s.tally.listedPeak, s.tally.hiddenPeak, s.tally.bound,
                           s.tally.withoutLevels);
        for (Slot& slot : s.slots)
            Release(slot);
        s.index.Clear();
        s.occ = {};
        s.slots.clear(), s.listed.clear(), s.excluded.clear(), s.lowDetail.clear(), s.toldRoots.clear();
        s.boundTold = false;
        s.built = false;
        s.tally = {};
    }

    const HorizonTally& HorizonCounts() { return g_state.tally; }
}
