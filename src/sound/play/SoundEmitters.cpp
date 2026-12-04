// SPDX-License-Identifier: GPL-3.0-or-later
// Retail sound emitters made with the client's map chunks: CMapChunk::CreateSoundEmitters (0x007C6060) makes a chunk's
// emitters from its MCSE records; the retail ones come from SoundEmitters.db2 instead and are made the same way, beside
// the client's, on the same list, so CMapChunk::Purge (0x007C3370) ends them as it ends its own.

#include "sound/play/SoundEmitters.hpp"
#include "sound/Emitters.hpp"

#include "gen/Types.gen.hpp"

#include "wxl/Db2.hpp"
#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/db2/SoundEmitterPillPoints.h"
#include "wxl/db2/SoundEmitters.h"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/SE2SoundKitObject.hpp"
#include "wxl/offsets/SE2SoundKitProperties.hpp"
#include "wxl/offsets/SI2.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace wxl_modern_adt::sound
{
    namespace
    {
        using gen::CMapChunk;
        using gen::SE2SoundKitObject;

        // SE2SoundKitProperties (SoundInterface2.h, 0xE8 bytes), as CreateSoundEmitters fills it after ResetToDefaults
        // (0x004C5990): m_coneOrientation (+0x58) the emitter's second vector, m_forceLoop (+0xE4) 1.
        struct alignas(4) KitProperties
        {
            uint8_t head[0x58];
            const void* coneOrientation; // 0x58
            uint8_t middle[0xE4 - 0x5C];
            int32_t forceLoop; // 0xE4
        };
        static_assert(offsetof(KitProperties, coneOrientation) == 0x58 && offsetof(KitProperties, forceLoop) == 0xE4 &&
                      sizeof(KitProperties) == 0xE8);

        namespace stock
        {
            // CMapChunk::CreateSoundEmitters: thiscall, one unused stack argument (ret 4).
            using CreateFn = void(__fastcall*)(CMapChunk* chunk, void* edx, uint32_t arg);
            // CMapChunk::Purge: thiscall.
            using PurgeFn = void(__fastcall*)(CMapChunk* chunk, void* edx);

            inline const auto SMemAlloc =
                reinterpret_cast<void*(__stdcall*)(size_t, const char*, int32_t, uint32_t)>(::wxl::offsets::SMemAlloc);
            // SE2SoundKitObject::SE2SoundKitObject (0x004C7410): the link zeroed, SESound made, the ids zeroed; returns this.
            inline const auto ObjectCtor =
                reinterpret_cast<SE2SoundKitObject*(__fastcall*)(SE2SoundKitObject*, void*)>(::wxl::offsets::SE2SoundKitObject::ctor);
            // TSList::LinkToTail for lists whose link starts the node (0x0086E200), as CreateSoundEmitters calls it at
            // 0x007C60E4 on &chunk->m_soundHandleList: thiscall (list; node), ret 4.
            inline const auto LinkToTail = reinterpret_cast<void(__fastcall*)(void* list, void*, SE2SoundKitObject*)>(0x0086E200);
            inline const auto ResetToDefaults =
                reinterpret_cast<void(__fastcall*)(KitProperties*, void*)>(::wxl::offsets::SE2SoundKitProperties::ResetToDefaults);
            inline const auto PlaySoundKit = reinterpret_cast<PlayKitFn>(::wxl::offsets::SI2::PlaySoundKit);
            // SI2::Set3DPosition (0x004C5B90, cdecl): the object's advanced sound and its SESound moved, as
            // CObjectEffect::UpdateLoopingEffect moves its own each update.
            inline const auto Set3DPosition = reinterpret_cast<int32_t(__cdecl*)(SE2SoundKitObject*, const Point*)>(::wxl::offsets::SI2::Set3DPosition);
            // SI2::GetListenerPosition (0x004C5B40, cdecl): 0 and the listener's position.
            inline const auto GetListenerPosition = reinterpret_cast<int32_t(__cdecl*)(Point*)>(::wxl::offsets::SI2::GetListenerPosition);
            // The client's own allocation tag for a chunk's sound object: ".\\MapChunk.cpp" (0x00A40378), line 0x241.
            inline const char* const kMapChunkFile = reinterpret_cast<const char*>(0x00A40378);
            constexpr int32_t kMapChunkLine = 0x241;
            inline auto& s_mapId = *reinterpret_cast<int32_t*>(::wxl::offsets::s_mapId);
        }

        void __fastcall CreateSoundEmitters(CMapChunk* chunk, void* edx, uint32_t arg);
        void __fastcall PurgeChunk(CMapChunk* chunk, void* edx);
        wxl::Hook<stock::CreateFn> g_create;
        wxl::Hook<stock::PurgeFn> g_purge;
        const wxl::Service<wxl::Db2> g_db2;
        PlayKitFn g_play = nullptr;
        bool g_lines = true;

        // The tables, read once on the first chunk; failed stays failed (told once).
        enum class Load : uint8_t
        {
            NotYet,
            Loaded,
            Failed,
        };
        Load g_load = Load::NotYet;
        std::unique_ptr<Table> g_table;
        MapIndex g_index;

        /// A line playing, moved to its point nearest the listener each frame until its chunk is purged.
        struct LiveLine
        {
            CMapChunk* chunk;
            SE2SoundKitObject* object;
            uint32_t emitter;
        };
        std::vector<LiveLine> g_live;
        Point g_lastListener{1e30f, 1e30f, 1e30f};

        /// What one tile made since it was last told, and the map's total.
        struct Tally
        {
            uint32_t made = 0, points = 0, lines = 0;
            std::map<int32_t, uint32_t> notPlayed; // SI2::PlaySoundKit's reason -> count
        };
        std::map<std::pair<int, int>, Tally> g_pending;
        Tally g_total;
        uint32_t g_tileLoads = 0;

        /// Not one of SI2::PlaySoundKit's: no memory for the emitter's sound object (SMemAlloc gave none), the emitter not made.
        constexpr int32_t kNoObject = -1;

        /// SI2::PlaySoundKit's reasons (SoundInterface2.cpp 666-909), and kNoObject.
        const char* Reason(int32_t code)
        {
            switch (code)
            {
            case kNoObject: return "no memory for its sound object, not made";
            case 5: return "kit unknown to the client";
            case 6: return "kit without files";
            case 8: return "bad channel group";
            case 9: return "sound effects off";
            case 10: return "music off";
            case 11: return "ambience off";
            case 14: return "channel group full";
            case 15: return "suppressed or the same kit nearby";
            case 16: return "no file played";
            case 17: return "sound off";
            case 20: return "file download pending";
            default: return "other";
            }
        }

        std::string Reasons(const std::map<int32_t, uint32_t>& codes)
        {
            std::string out;
            for (const auto& [code, count] : codes)
            {
                if (!out.empty())
                    out += ", ";
                out += std::string(Reason(code)) + " (" + std::to_string(code) + "): " + std::to_string(count);
            }
            return out;
        }

        /// SoundEmitters through wxl.db2's typed table, under the names the reader asks its fields by. The row last asked is
        /// kept: the reader asks each field of a row in turn.
        class EmitterRows final : public Rows
        {
        public:
            explicit EmitterRows(const WXL_Db2SoundEmittersApi& api) : m_api(api) {}
            uint32_t Count() const override { return m_api.Count(); }
            uint32_t Value(uint32_t row, const char* field, uint32_t element) const override
            {
                const WXL_Db2SoundEmittersRow* r = At(row);
                if (!r)
                    return 0;
                if (std::strcmp(field, "ID") == 0)
                    return r->id;
                if (std::strcmp(field, "SoundEntriesID") == 0)
                    return r->soundEntriesId;
                if (std::strcmp(field, "EmitterType") == 0)
                    return r->emitterType;
                if (std::strcmp(field, "PhaseID") == 0)
                    return r->phaseId;
                if (std::strcmp(field, "PhaseGroupID") == 0)
                    return r->phaseGroupId;
                if (std::strcmp(field, "PhaseUseFlags") == 0)
                    return r->phaseUseFlags;
                if (std::strcmp(field, "Flags") == 0)
                    return r->flags;
                if (std::strcmp(field, "WorldStateExpressionID") == 0)
                    return r->worldStateExpressionId;
                if (element < 3 && std::strcmp(field, "Position") == 0)
                    return std::bit_cast<uint32_t>(r->position[element]);
                if (element < 3 && std::strcmp(field, "Direction") == 0)
                    return std::bit_cast<uint32_t>(r->direction[element]);
                return 0;
            }
            uint32_t ParentId(uint32_t row) const override
            {
                const WXL_Db2SoundEmittersRow* r = At(row);
                return r ? r->mapId : 0;
            }

        private:
            const WXL_Db2SoundEmittersRow* At(uint32_t row) const
            {
                if (row != m_row)
                {
                    m_cached = {};
                    m_cached.structSize = sizeof m_cached;
                    m_valid = m_api.At(row, &m_cached) != 0;
                    m_row = row;
                }
                return m_valid ? &m_cached : nullptr;
            }

            const WXL_Db2SoundEmittersApi& m_api;
            mutable uint32_t m_row = ~0u;
            mutable bool m_valid = false;
            mutable WXL_Db2SoundEmittersRow m_cached{};
        };

        /// SoundEmitterPillPoints the same way.
        class PillRows final : public Rows
        {
        public:
            explicit PillRows(const WXL_Db2SoundEmitterPillPointsApi& api) : m_api(api) {}
            uint32_t Count() const override { return m_api.Count(); }
            uint32_t Value(uint32_t row, const char* field, uint32_t element) const override
            {
                const WXL_Db2SoundEmitterPillPointsRow* r = At(row);
                if (!r)
                    return 0;
                if (std::strcmp(field, "SoundEmittersID") == 0)
                    return r->soundEmittersId;
                if (std::strcmp(field, "PointIndex") == 0)
                    return r->pointIndex;
                if (element < 3 && std::strcmp(field, "Position") == 0)
                    return std::bit_cast<uint32_t>(r->position[element]);
                return 0;
            }
            uint32_t ParentId(uint32_t row) const override
            {
                const WXL_Db2SoundEmitterPillPointsRow* r = At(row);
                return r ? r->soundEmittersId : 0;
            }

        private:
            const WXL_Db2SoundEmitterPillPointsRow* At(uint32_t row) const
            {
                if (row != m_row)
                {
                    m_cached = {};
                    m_cached.structSize = sizeof m_cached;
                    m_valid = m_api.At(row, &m_cached) != 0;
                    m_row = row;
                }
                return m_valid ? &m_cached : nullptr;
            }

            const WXL_Db2SoundEmitterPillPointsApi& m_api;
            mutable uint32_t m_row = ~0u;
            mutable bool m_valid = false;
            mutable WXL_Db2SoundEmitterPillPointsRow m_cached{};
        };

        /// SoundEmitters and SoundEmitterPillPoints read through wxl.db2's typed tables, kept decoded.
        bool LoadTables()
        {
            if (g_load != Load::NotYet)
                return g_load == Load::Loaded;
            g_load = Load::Failed;
            const wxl::Db2* service = g_db2.Get();
            if (!service)
            {
                wxl::Log::Warn("sound emitters: the wxl.db2 service is absent (wxl-db2 not loaded): no retail emitters");
                return false;
            }
            const WXL_Db2SoundEmittersApi* emitters = service->Get<WXL_Db2SoundEmittersApi>();
            if (!emitters || emitters->Status() <= 0)
            {
                wxl::Log::Warn("sound emitters: {} not read: the table is not there or does not match its declaration", kEmitterFile);
                return false;
            }
            const WXL_Db2SoundEmitterPillPointsApi* pills = service->Get<WXL_Db2SoundEmitterPillPointsApi>();
            if (pills && pills->Status() <= 0)
                pills = nullptr;
            const EmitterRows emitterRows(*emitters);
            std::unique_ptr<PillRows> pillRows;
            if (pills)
                pillRows = std::make_unique<PillRows>(*pills);
            else
                wxl::Log::Warn("sound emitters: without {} every line plays as its first point", kPillFile);
            g_table = std::make_unique<Table>(Read(emitterRows, pillRows.get()));
            g_load = Load::Loaded;
            wxl::Log::Info("sound emitters: {} rows, {} line points read from the retail tables", g_table->emitters.size(),
                           g_table->points.size());
            return true;
        }

        void TellPending()
        {
            for (const auto& [tile, t] : g_pending)
            {
                if (t.notPlayed.empty())
                    wxl::Log::Info("sound emitters: tile {},{}: {} made ({} point, {} line)", tile.first, tile.second, t.made,
                                   t.points, t.lines);
                else
                    wxl::Log::Info("sound emitters: tile {},{}: {} made ({} point, {} line); not played: {}", tile.first,
                                   tile.second, t.made, t.points, t.lines, Reasons(t.notPlayed));
            }
            g_tileLoads += static_cast<uint32_t>(g_pending.size());
            g_pending.clear();
        }

        void TellMap()
        {
            TellPending();
            if (!g_index.Built() || !g_index.Rows())
                return;
            wxl::Log::Info("sound emitters: map {}: {} rows; {} made over {} tile loads ({} point, {} line), {} placed per load; "
                           "left out: {} phased, {} on a condition, {} lines (off), {} of another type, {} off the grid{}{}",
                           g_index.Map(), g_index.Rows(), g_total.made, g_tileLoads, g_total.points, g_total.lines, g_index.Made(),
                           g_index.Skipped(Skip::Phase), g_index.Skipped(Skip::Condition), g_index.Skipped(Skip::Line),
                           g_index.Skipped(Skip::Type), g_index.OffGrid(), g_total.notPlayed.empty() ? "" : "; not played: ",
                           Reasons(g_total.notPlayed));
        }

        /// The map's emitters indexed when the chunk's map is not the one indexed.
        bool IndexFor(uint32_t map)
        {
            if (g_index.Built() && g_index.Map() == map)
                return true;
            TellMap();
            g_total = {};
            g_tileLoads = 0;
            g_index.Build(*g_table, map, g_lines);
            if (g_index.Rows())
                wxl::Log::Info("sound emitters: map {}: {} rows, {} to make with their chunks", map, g_index.Rows(), g_index.Made());
            return true;
        }

        Point Listener()
        {
            Point at{};
            stock::GetListenerPosition(&at);
            return at;
        }

        /// One retail emitter made on a chunk, as CreateSoundEmitters makes one of its MCSE records (0x007C60A0..0x007C611B).
        void Make(CMapChunk* chunk, const Emitter& e, uint32_t index, Tally& tile)
        {
            auto* object = static_cast<SE2SoundKitObject*>(stock::SMemAlloc(sizeof(SE2SoundKitObject), stock::kMapChunkFile, stock::kMapChunkLine, 0));
            // No memory for its sound object: the emitter is not made (TSList::LinkToTail writes through the node it is given),
            // counted with the reasons not played (kNoObject).
            if (!object)
            {
                ++tile.notPlayed[kNoObject];
                return;
            }
            stock::ObjectCtor(object, nullptr);
            stock::LinkToTail(&chunk->m_soundHandleList, nullptr, object);
            KitProperties properties;
            stock::ResetToDefaults(&properties, nullptr);
            properties.coneOrientation = &e.direction;
            properties.forceLoop = 1;
            const bool line = IsLine(e);
            // A line starts at its point nearest the listener and follows it (Update). Not confirmed: retail hears a line emitter
            // from its nearest point; the client has only points.
            const Point at = line ? NearestOnLine({g_table->points.data() + e.firstPoint, e.pointCount}, Listener()) : e.position;
            const int32_t result = (g_play ? g_play : stock::PlaySoundKit)(static_cast<int32_t>(e.kit), &at, object, &properties, 0,
                                                                            nullptr, 1, 0);
            ++tile.made;
            ++(line ? tile.lines : tile.points);
            if (result)
                ++tile.notPlayed[result];
            else if (line)
            {
                g_live.push_back({chunk, object, index});
                g_lastListener = {1e30f, 1e30f, 1e30f}; // every line placed again on the next frame
            }
        }

        void __fastcall CreateSoundEmitters(CMapChunk* chunk, void* edx, uint32_t arg)
        {
            // The client's guard: a chunk whose list holds sounds already is not made again.
            const auto next = reinterpret_cast<uintptr_t>(chunk->m_soundHandleList.m_terminator.m_next);
            const bool empty = (next & 1) || next == 0;
            g_create(chunk, edx, arg);
            if (!empty || !LoadTables() || !IndexFor(static_cast<uint32_t>(stock::s_mapId)))
                return;
            const int column = chunk->m_cOffset.x;
            const int row = chunk->m_cOffset.y;
            const auto made = g_index.InChunk(column, row);
            if (made.empty())
                return;
            Tally& tile = g_pending[{column / 16, row / 16}];
            const Tally before = tile;
            for (const uint32_t index : made)
                Make(chunk, g_table->emitters[index], index, tile);
            g_total.made += tile.made - before.made;
            g_total.points += tile.points - before.points;
            g_total.lines += tile.lines - before.lines;
            for (const auto& [code, count] : tile.notPlayed)
            {
                const auto was = before.notPlayed.find(code);
                g_total.notPlayed[code] += count - (was == before.notPlayed.end() ? 0 : was->second);
            }
        }

        /// The chunk's lines forgotten before the client frees its sound objects.
        void __fastcall PurgeChunk(CMapChunk* chunk, void* edx)
        {
            if (!g_live.empty())
                std::erase_if(g_live, [chunk](const LiveLine& l) { return l.chunk == chunk; });
            g_purge(chunk, edx);
        }
    }

    void SetKitPlayer(PlayKitFn play) { g_play = play; }

    void Install(bool on, bool lines)
    {
        if (!on)
        {
            wxl::Log::Info("sound emitters: off");
            return;
        }
        g_lines = lines;
        // The purge first: no line is followed without it.
        if (!g_purge.Attach("CMapChunk::Purge (sound emitters)", ::wxl::offsets::CMapChunk::Purge, &PurgeChunk))
        {
            wxl::Log::Warn("sound emitters: CMapChunk::Purge not hooked: no retail emitters");
            return;
        }
        if (!g_create.Attach("CMapChunk::CreateSoundEmitters", ::wxl::offsets::CMapChunk::CreateSoundEmitters, &CreateSoundEmitters))
            wxl::Log::Warn("sound emitters: CMapChunk::CreateSoundEmitters not hooked: no retail emitters");
        else
            wxl::Log::Info("sound emitters: on, made with their chunks (SoundEmitters.db2){}",
                           lines ? "; lines from their point nearest the listener (not confirmed)" : "; lines left out");
    }

    void Update()
    {
        if (!g_pending.empty())
            TellPending();
        if (g_live.empty())
            return;
        const Point at = Listener();
        const float dx = at.x - g_lastListener.x, dy = at.y - g_lastListener.y, dz = at.z - g_lastListener.z;
        // A quarter of a yard: closer moves change no line's nearest point audibly.
        if (dx * dx + dy * dy + dz * dz < 0.0625f)
            return;
        g_lastListener = at;
        for (const LiveLine& l : g_live)
        {
            const Emitter& e = g_table->emitters[l.emitter];
            const Point p = NearestOnLine({g_table->points.data() + e.firstPoint, e.pointCount}, at);
            stock::Set3DPosition(l.object, &p);
        }
    }

    void Summary()
    {
        TellMap();
        g_total = {};
        g_tileLoads = 0;
        g_index = MapIndex{};
    }
}
