// SPDX-License-Identifier: GPL-3.0-or-later
// The ground query's clean-room checks. Beside Wow.exe's own CMap::QueryGroundTypeTerrain (cdecl, by its address), the
// client's record lookup left as it is (not stood in for) over a ground effect table filled in place (its ids' range
// and rows by id), the loaded area stood in for and its arguments kept: each cell, effects without a row, the table
// part the lookup is given in ecx, and NaN positions. Then what the native does differently, on its own: a split tile
// of eight layers, its layers past four by MPTX's bits. Included by GroundQueryTest.cpp, after its helpers.

#include "GroundFixture.hpp"
#include "bind/GroundEffects.hpp"

#include "wxl/offsets/free/G.hpp"

#include <cmath>
#include <limits>

namespace
{
    CMapArea g_cleanArea;
    GroundEffectTextureRec g_cleanRows[8];
    GroundEffectTextureRec* g_cleanRowsById[8];
    int32_t g_cleanAreaX = -1, g_cleanAreaY = -1;
    uintptr_t g_cleanEcx = 0;
    int32_t g_cleanId = 0;

    CMapArea* __cdecl CleanLoadedArea(int32_t x, int32_t y) { return g_cleanAreaX = x, g_cleanAreaY = y, &g_cleanArea; }

    /// The lookup stood in for only to see what it is given: its ecx and the id, then the row from the table above.
    GroundEffectTextureRec* __fastcall CleanRecordSeen(void* ecx, void*, int32_t id)
    {
        g_cleanEcx = reinterpret_cast<uintptr_t>(ecx), g_cleanId = id;
        return id >= 100 && id < 108 ? g_cleanRowsById[id - 100] : nullptr;
    }

    struct CleanAnswer
    {
        bool ok;
        uint32_t type;
        int32_t areaX, areaY;
        bool operator==(const CleanAnswer&) const = default;
    };

    CleanAnswer CleanAsk(QueryFn fn, C3Vector pos)
    {
        g_cleanAreaX = g_cleanAreaY = -1;
        uint32_t type = 0xDEAD;
        const bool ok = fn(&pos, &type);
        return {ok, ok ? type : 0xDEAD, g_cleanAreaX, g_cleanAreaY};
    }

    /// A position inside cell (row, col) of a chunk away from the map's origin.
    C3Vector CleanCellCentre(int row, int col)
    {
        const int32_t cellX = 8 * 20 + col, cellY = 8 * 30 + row;
        return {17066.666f - (cellY + 0.5f) / 0.24f, 17066.666f - (cellX + 0.5f) / 0.24f, 0.0f};
    }

    void CleanroomQuery()
    {
        const auto mine = &native::CMap_QueryGroundTypeTerrain;
        const auto theirs = reinterpret_cast<QueryFn>(off::CMap::QueryGroundTypeTerrain);
        auto& db = *reinterpret_cast<WowClientDB_GroundEffectTextureRec*>(off::g_groundEffectTextureDB);
        const WowClientDB_GroundEffectTextureRec keptDb = db;
        for (int k = 0; k < 8; ++k)
            g_cleanRows[k].m_id = 100 + k, g_cleanRows[k].m_sound = 2000 + k, g_cleanRowsById[k] = &g_cleanRows[k];
        g_cleanRowsById[6] = nullptr;   // effect 106: no row
        db.m_minID = 100, db.m_maxID = 107, db.m_recordsById = g_cleanRowsById, db.m_numRecords = 8;
        stock::Stub(off::CMap::GetLoadedArea, reinterpret_cast<const void*>(&CleanLoadedArea));
        native::g_groundQuery = {true, true};

        static Chunk c;
        for (CMapChunk*& chunk : g_cleanArea.m_mapChunks)
            chunk = &c.chunk;
        c.LowRes(0);
        c.header.m_nLayers = 4;
        c.chunk.m_layers = c.layers;
        c.layers[0].m_offectId = 101, c.layers[1].m_offectId = 106, c.layers[2].m_offectId = 0, c.layers[3].m_offectId = 107;

        // The client's lookup over the filled table: every cell, rows present and absent.
        bool same = true, expected = true;
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
            {
                const CleanAnswer ours = CleanAsk(mine, CleanCellCentre(row, col));
                same &= ours == CleanAsk(theirs, CleanCellCentre(row, col));
                const uint32_t layer = (row + col) & 3;
                expected &= layer == 0 ? ours.ok && ours.type == 2001 : layer == 3 ? ours.ok && ours.type == 2007 : !ours.ok;
            }
        Check(same, "QueryGroundTypeTerrain, the client's lookup not stood in for: the native's answers are Wow.exe's");
        Check(expected, "QueryGroundTypeTerrain, filled table: a row's sound, no answer for an effect without a row or 0");

        // What the lookup is given in ecx: the table's IDatabase part, as Wow.exe gives it.
        stock::Stub(off::WowClientDB_LiquidTypeRec::GetRecord, reinterpret_cast<const void*>(&CleanRecordSeen));
        g_cleanEcx = 0, g_cleanId = 0;
        const CleanAnswer wowSeen = CleanAsk(theirs, CleanCellCentre(0, 0));
        const uintptr_t wowEcx = g_cleanEcx;
        const int32_t wowId = g_cleanId;
        g_cleanEcx = 0, g_cleanId = 0;
        const CleanAnswer ourSeen = CleanAsk(mine, CleanCellCentre(0, 0));
        std::printf("     record lookup: ecx 0x%08X (Wow.exe), 0x%08X (native), the table at 0x%08X\n", static_cast<uint32_t>(wowEcx),
                    static_cast<uint32_t>(g_cleanEcx), static_cast<uint32_t>(off::g_groundEffectTextureDB));
        Check(wowEcx == g_cleanEcx && wowId == g_cleanId && wowSeen == ourSeen,
              "QueryGroundTypeTerrain: the record lookup given the same ecx and id as Wow.exe's");
        Check(g_cleanEcx == off::g_groundEffectTextureDB + 0x18 && g_cleanId == 101,
              "QueryGroundTypeTerrain: ecx the ground effect table's IDatabase part (the table + 0x18)");
        stock::Unstub(off::WowClientDB_LiquidTypeRec::GetRecord);

        // NaN coordinates pass the bounds; infinities do not.
        const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
        const C3Vector inside = CleanCellCentre(3, 5);
        const C3Vector odd[] = {{nan, nan, 0.0f}, {nan, inside.y, 0.0f}, {inside.x, nan, 0.0f}, {-nan, -nan, 0.0f},
                                {inf, inside.y, 0.0f}, {inside.x, -inf, 0.0f}, {nan, inf, 0.0f}};
        bool nanSame = true;
        for (const C3Vector& pos : odd)
        {
            const CleanAnswer ours = CleanAsk(mine, pos), wow = CleanAsk(theirs, pos);
            if (!(ours == wow))
                std::printf("     (%g, %g): Wow.exe %d %u area %d,%d, native %d %u area %d,%d\n", pos.x, pos.y, wow.ok, wow.type,
                            wow.areaX, wow.areaY, ours.ok, ours.type, ours.areaX, ours.areaY);
            nanSame &= ours == wow;
        }
        Check(nanSame, "QueryGroundTypeTerrain, NaN and infinite coordinates: the native's answers are Wow.exe's");
        Check(CleanAsk(mine, odd[0]) == CleanAnswer{true, 2001, 0, 0},
              "QueryGroundTypeTerrain, NaN position: tile 0, chunk 0, cell 0 (the base layer's row here)");

        // A split tile of eight layers (the native alone): each cell's layer of eight, MPTX's bits its high ones.
        {
            std::mt19937 rng(31);
            ground::Chunk split;
            split.Make(rng, 0, false, false);
            split.Header().m_flags = 0, split.Header().m_holes = 0;
            for (int k = 0; k < 8; ++k)
                g_cleanRowsById[k] = &g_cleanRows[k], split.layers[k].m_offectId = 100 + k;
            uint16_t high[8];
            for (int row = 0; row < 8; ++row)
            {
                const uint16_t low = static_cast<uint16_t>(rng());
                std::memcpy(split.Header().m_lowQualityTextureMap + 2 * row, &low, 2);
                high[row] = static_cast<uint16_t>(rng());
            }
            split.Sub("MPTX", high, 16);
            ground::SplitOne one;
            one.Attach(split.chunk, 8);
            for (CMapChunk*& chunk : g_cleanArea.m_mapChunks)
                chunk = &split.chunk;
            bool layered = true, past = false;
            for (int row = 0; row < 8; ++row)
                for (int col = 0; col < 8; ++col)
                {
                    // Four bits name up to 16 layers; one past the chunk's eight is read as the base layer.
                    const uint32_t bits = wxl_modern_adt::bind::PredominantLayer(&split.chunk, high, row, col);
                    const uint32_t layer = bits < 8 ? bits : 0;
                    past |= layer >= 4;
                    layered &= CleanAsk(mine, CleanCellCentre(row, col)) == CleanAnswer{true, 2000 + layer, 160 >> 7, 240 >> 7};
                }
            Check(layered && past, "QueryGroundTypeTerrain, split tile of eight layers: each cell's sound from its layer of eight");
            one.split->chunks->layers[16 * 5 + 3] = 5;
            bool bounded = true;
            for (int row = 0; row < 8; ++row)
                for (int col = 0; col < 8; ++col)
                {
                    const uint32_t layer = wxl_modern_adt::bind::PredominantLayer(&split.chunk, high, row, col);
                    bounded &= CleanAsk(mine, CleanCellCentre(row, col)).type == 2000 + (layer < 5 ? layer : 0);
                }
            Check(bounded, "QueryGroundTypeTerrain, split tile of five layers: a cell naming a layer past them reads the base layer");
            for (CMapChunk*& chunk : g_cleanArea.m_mapChunks)
                chunk = &c.chunk;
        }

        stock::Unstub(off::CMap::GetLoadedArea);
        db = keptDb;
    }
}
