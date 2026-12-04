// SPDX-License-Identifier: GPL-3.0-or-later
// A split tile's doodads made when the client could draw them: the tile's table and each chunk's plan.

#include "native/FarCreate.hpp"

#include "bind/ChunkLayers.hpp"
#include "bind/SplitTile.hpp"
#include "far/Area.hpp"
#include "far/Obj1.hpp"
#include "native/FarState.hpp"
#include "native/Natives.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/CWorldView.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/mem/Accounts.hpp"

#include <cstring>
#include <vector>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;
        inline const auto FreeAsyncLoadBuffer = reinterpret_cast<off::CMapArea::FreeAsyncLoadBufferFn>(off::CMapArea::FreeAsyncLoadBuffer);
        wxl::mem::Account g_tables("adt.far");
        constexpr float kSizeShare = 0.1f;

        distance::Thresholds ClientThresholds()
        {
            distance::Thresholds t;
            std::memcpy(t.size, reinterpret_cast<const void*>(off::CWorldView::s_fadeSize), sizeof t.size);
            std::memcpy(t.distSqr, reinterpret_cast<const void*>(off::CWorldView::s_fadeDistSqr), sizeof t.distSqr);
            return t;
        }

        uint64_t Fnv(const char* text, size_t size)
        {
            uint64_t hash = 0xcbf29ce484222325ull;
            for (size_t i = 0; i < size && text[i]; ++i)
            {
                const char c = text[i] >= 'A' && text[i] <= 'Z' ? static_cast<char>(text[i] + 32) : text[i];
                hash = (hash ^ static_cast<uint8_t>(c == '/' ? '\\' : c)) * 0x100000001b3ull;
            }
            return hash | (1ull << 63);
        }
    }

    namespace far_state
    {
        State& Get()
        {
            static State state;
            return state;
        }

        distance::Rules Rules()
        {
            distance::Rules rules;
            rules.createMargin = g_far.margin;
            rules.sizeShare = kSizeShare;
            rules.freeAfter = g_far.freeAfter;
            rules.freeMargin = g_far.freeMargin;
            return rules;
        }

        distance::View CurrentView()
        {
            distance::View v;
            std::memcpy(v.camera, reinterpret_cast<const void*>(off::CWorldScene::s_camPos), sizeof v.camera);
            std::memcpy(v.player, reinterpret_cast<const void*>(off::World::s_currentWorldPos), sizeof v.player);
            v.farClip = *reinterpret_cast<const float*>(off::World::s_farClip);
            v.t = ClientThresholds();
            float dir[3];
            std::memcpy(dir, reinterpret_cast<const void*>(off::CWorldScene::camVec), sizeof dir);
            const auto* corners = reinterpret_cast<const float(*)[3]>(off::CWorldScene::s_frustumCorners);
            v.stretch = distance::FrustumStretch(corners, 8, v.camera, dir);
            return v;
        }

        void BoxOf(const CMapChunk* chunk, float (&box)[6])
        {
            const CAaBox& b = chunk->m_bbox;
            box[0] = b.b.x, box[1] = b.b.y, box[2] = b.b.z, box[3] = b.t.x, box[4] = b.t.y, box[5] = b.t.z;
        }
    }

    uint64_t FarModelKey(const CMapArea* area, uint32_t ref)
    {
        if (!area->m_doodadDef || ref >= static_cast<uint32_t>(area->m_doodadDefCount))
            return 0;
        const SMDoodadDef& def = area->m_doodadDef[ref];
        if (def.m_flags & 0x40)
            return (1ull << 32) | def.m_nameId;
        const bind::SplitArea* split = bind::FindSplit(area);
        if (!split || def.m_nameId >= split->m2NameCount || area->m_modelFilenamesOffsets[def.m_nameId] >= split->m2NamesSize)
            return 0;
        const uint32_t at = area->m_modelFilenamesOffsets[def.m_nameId];
        const uint64_t key = Fnv(area->m_m2FileNames + at, split->m2NamesSize - at);
        far_state::State& s = far_state::Get();
        if (s.names.size() < 4096 && !s.names.count(key))
            s.names.emplace(key, std::string(area->m_m2FileNames + at, strnlen(area->m_m2FileNames + at, split->m2NamesSize - at)));
        return key;
    }

    void TakeFarFile(CMapArea* area, bind::SplitArea& split)
    {
        bind::SplitFile& file = split.files[bind::kObj1];
        if (!g_far.create || !file.buffer || split.files[bind::kObj0].buffer == nullptr || !split.chunks)
            return;
        far_state::State& s = far_state::Get();
        const bind::SplitFile& obj0 = split.files[bind::kObj0];
        const std::span<const uint8_t> obj0Bytes(static_cast<const uint8_t*>(obj0.buffer), obj0.size);
        std::vector<std::span<const uint32_t>> refs(bind::kChunks);
        for (uint32_t i = 0; i < bind::kChunks; ++i)
        {
            bind::SplitChunkParts parts;
            bind::ReadObj0Chunk(obj0Bytes, split.chunks->obj0[i], parts);
            refs[i] = {parts.doodadRefs, parts.doodadRefs ? parts.doodadRefCount : 0};
        }
        const auto* nearList = reinterpret_cast<const distance::DoodadRecord*>(area->m_doodadDef);
        const size_t nearCount = area->m_doodadDef ? static_cast<size_t>(area->m_doodadDefCount) : 0;
        auto* table = new distance::AreaTable(distance::BuildAreaTable({static_cast<const uint8_t*>(file.buffer), file.size},
                                                             {nearList, nearCount}, refs, ClientThresholds(), kSizeShare));
        FreeAsyncLoadBuffer(file.buffer, file.size);
        bind::CountFileFreed(bind::kObj1, file.size);
        file.buffer = nullptr;
        file.size = 0;

        split.farTable = table;
        g_tables.Load(table->Bytes(), table->Bytes());
        s.tableBytes += table->Bytes();
        s.tableBytesPeak = s.tableBytes > s.tableBytesPeak ? s.tableBytes : s.tableBytesPeak;
        ++s.counters.tiles;
        if (!s.told)
        {
            wxl::Log::Info("distance detail: a split tile's doodads made within their draw distance + {} yd, told by its _obj1",
                           static_cast<int>(g_far.margin));
            s.told = true;
        }
        if (table->problems || table->withoutFar)
        {
            s.counters.problemTiles += table->problems ? 1 : 0;
            if (s.problemLines++ < 8)
            {
                char text[160];
                distance::ProblemText(table->problems, text, sizeof text);
                wxl::Log::Warn("distance detail: tile {},{}: {} of its {} doodads without a far record{}{}: made at once, as the client makes them",
                               area->m_index.x, area->m_index.y, table->withoutFar, nearCount, table->problems ? ", its _obj1 " : "", text);
            }
        }
    }

    void ReleaseFarTable(bind::SplitArea& split)
    {
        far_state::State& s = far_state::Get();
        std::vector<void*> chunks;
        s.registry.Each([&](distance::ChunkList& list) {
            if (list.area == split.area)
                chunks.push_back(list.chunk);
        });
        for (void* chunk : chunks)
            s.registry.Forget(chunk, s.counters);
        if (auto* table = static_cast<distance::AreaTable*>(split.farTable))
        {
            g_tables.Free(table->Bytes());
            s.tableBytes -= table->Bytes();
            delete table;
        }
        split.farTable = nullptr;
    }

    FarPlan::FarPlan(CMapChunk* chunk, CMapArea* area, const bind::SplitArea* split, const uint32_t* refs, uint32_t count)
    {
        if (!g_far.create || !split || !split->farTable || !count)
            return;
        const auto& table = *static_cast<const distance::AreaTable*>(split->farTable);
        far_state::State& s = far_state::Get();
        m_active = true;
        m_list.chunk = chunk;
        m_list.area = area;
        m_list.refs.assign(refs, refs + count);
        m_list.level.resize(count);
        m_list.state.assign(count, distance::ChunkList::kMade);
        m_list.links.assign(count, nullptr);
        m_list.ordered = (*reinterpret_cast<const uint32_t*>(off::CMap::header) & 0x8) != 0;

        // The chunk's box reaches its doodads' tops at once (the client raises it as each loads).
        const float top = table.chunkTop[bind::ChunkIndex(chunk) % distance::kTileChunks];
        if (top > chunk->m_bbox.t.z)
            chunk->m_bbox.t.z = top;

        const distance::View view = far_state::CurrentView();
        const distance::Rules rules = far_state::Rules();
        float box[6];
        far_state::BoxOf(chunk, box);
        const float away = distance::BoxDistance(box, view), extent = distance::BoxExtent(box);
        const bool anyFlagged = s.guard.AnyFlagged();
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint8_t level = refs[i] < table.level.size() ? table.level[refs[i]] : distance::kUnknownLevel;
            m_list.level[i] = level;
            ++s.counters.refs;
            s.counters.withoutFar += level == distance::kUnknownLevel ? 1 : 0;
            // In an ordered list, everything after a waiting ref waits too (made later in order).
            const bool now = (m_list.ordered && m_list.waiting) ? false
                           : level == distance::kUnknownLevel || distance::Due(level, away, extent, view, rules) ||
                                 (anyFlagged && s.guard.Flagged(FarModelKey(area, refs[i])));
            if (now)
                continue;
            m_list.state[i] = distance::ChunkList::kWaiting;
            ++m_list.waiting;
        }
    }

    void FarPlan::Made(uint32_t position, CMapBaseObjLink* link, CMapDoodadDef* def)
    {
        if (!m_active)
            return;
        far_state::State& s = far_state::Get();
        m_list.links[position] = link;
        m_list.state[position] = link ? distance::ChunkList::kMade : distance::ChunkList::kSkipped;
        if (!def)
            return;
        ++s.counters.atOnce;
        const auto* area = static_cast<const CMapArea*>(m_list.area);
        const uint32_t ref = m_list.refs[position];
        s.guard.Made(FarModelKey(area, ref), area->m_doodadDef[ref].m_uniqueId, m_list.level[position], false);
    }

    void FarPlan::Finish()
    {
        // With FarFree every chunk keeps its list: its made doodads may be freed again once far behind.
        if (!m_active || (!m_list.waiting && !g_far.free))
            return;
        far_state::State& s = far_state::Get();
        s.registry.keep = g_far.free;
        s.counters.deferred += m_list.waiting;
        s.counters.waiting += m_list.waiting;
        far_state::NotePeak(s.counters);
        s.registry.Forget(m_list.chunk, s.counters);
        distance::ChunkList& list = s.registry.Add(m_list.chunk, m_list.area);
        list = std::move(m_list);
    }
}
