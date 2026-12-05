// SPDX-License-Identifier: GPL-3.0-or-later
// The native ground query beside Wow.exe's own: the same on whole chunks, bounded by the layers a chunk holds.

#include "Check.hpp"
#include "GroundFixture.hpp"
#include "HoleFixture.hpp"
#include "StockImage.hpp"
#include "bind/GroundEffects.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/WowClientDB.hpp"
#include "wxl/offsets/free/G.hpp"

#include <cmath>
#include <cstring>
#include <limits>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    namespace native = wxl_modern_adt::native;
    using namespace wxl_modern_adt::client;
    using test::Check;
    using test::Chunk;
    using test::kHighRes;

    // The loaded area: every chunk index gives the one chunk under test.
    CMapArea g_area;
    GroundEffectTextureRec g_effects[8];

    CMapArea* __cdecl FakeLoadedArea(int32_t, int32_t) { return &g_area; }

    // Ground effect records 100..107, each with its own sound.
    GroundEffectTextureRec* __fastcall FakeEffect(void*, void*, int32_t id)
    {
        return id >= 100 && id < 108 ? &g_effects[id - 100] : nullptr;
    }

    using QueryFn = bool(__cdecl*)(C3Vector*, uint32_t*);
    struct Ground
    {
        bool ok;
        uint32_t type;
        bool operator==(const Ground&) const = default;
    };

    /// The answer for cell (row, col) of the chunk: a position inside it, on a tile away from the map's origin.
    Ground GroundOf(QueryFn fn, int row, int col)
    {
        const int32_t cellX = 8 * 20 + col, cellY = 8 * 30 + row;
        C3Vector pos{17066.666f - (cellY + 0.5f) / 0.24f, 17066.666f - (cellX + 0.5f) / 0.24f, 0.0f};
        uint32_t type = 0xDEAD;
        const bool ok = fn(&pos, &type);
        return {ok, ok ? type : 0};
    }

    template <class F>
    bool EveryCell(F&& ok)
    {
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                if (!ok(row, col))
                    return false;
        return true;
    }
}

#include "CleanroomQueryTest.inl"

void GroundQuery()
{
    const auto mine = &native::CMap_QueryGroundTypeTerrain;
    const auto theirs = reinterpret_cast<QueryFn>(off::CMap::QueryGroundTypeTerrain);
    stock::Stub(off::CMap::GetLoadedArea, reinterpret_cast<const void*>(&FakeLoadedArea));
    stock::Stub(off::WowClientDB_LiquidTypeRec::GetRecord, reinterpret_cast<const void*>(&FakeEffect));
    for (int k = 0; k < 8; ++k)
        g_effects[k].m_sound = 1000 + k;
    static Chunk c;
    for (CMapChunk*& chunk : g_area.m_mapChunks)
        chunk = &c.chunk;
    native::g_groundQuery = {true, true};

    c.LowRes(0);
    Check(EveryCell([&](int row, int col) { return GroundOf(theirs, row, col) == Ground{true, 1000u + ((row + col) & 3)}; }),
          "QueryGroundTypeTerrain, Wow.exe's own: each cell the sound of the layer its low-quality map names");
    bool same = true;
    for (uint32_t mask = 0; mask < 0x10000 && same; mask += 0x111)
    {
        c.LowRes(static_cast<uint16_t>(mask));
        same = EveryCell([&](int row, int col) { return GroundOf(mine, row, col) == GroundOf(theirs, row, col); });
    }
    Check(same, "QueryGroundTypeTerrain, four layers, no high-res holes: the same as Wow.exe's for 4x4 masks");

    c.HighRes(kHighRes, 0x0001);
    Check(EveryCell([&](int row, int col) {
              return GroundOf(mine, row, col) ==
                     (Chunk::Bit(kHighRes, row, col) ? Ground{false, 0} : Ground{true, 1000u + ((row + col) & 3)});
          }),
          "QueryGroundTypeTerrain with 8x8 holes: no ground in a hole cell, each other cell its layer's");
    native::g_groundQuery = {false, true};
    Check(EveryCell([&](int row, int col) { return GroundOf(mine, row, col) == GroundOf(theirs, row, col); }),
          "QueryGroundTypeTerrain, Holes off: the client's 4x4 reading, as Wow.exe's");
    native::g_groundQuery = {true, true};

    // Fewer layers than the cells name: Wow.exe's own would read past them (not called here).
    c.LowRes(0);
    c.header.m_nLayers = 2;
    std::memset(&c.layers[2], 0xCC, 6 * sizeof c.layers[0]);
    Check(EveryCell([&](int row, int col) {
              const uint32_t k = (row + col) & 3;
              return GroundOf(mine, row, col) == Ground{true, 1000u + (k < 2 ? k : 0)};
          }),
          "native, 2 layers: cells naming layers 2 and 3 take the base layer's sound, nothing past the two read");
    c.header.m_nLayers = 1;
    Check(EveryCell([&](int row, int col) { return GroundOf(mine, row, col) == Ground{true, 1000}; }),
          "native, 1 layer: every cell the base layer's sound");
    c.header.m_nLayers = 4;
    c.chunk.m_layers = nullptr;
    Check(EveryCell([&](int row, int col) { return !GroundOf(mine, row, col).ok; }),
          "native, no MCLY (layers cut away): no ground type, the client's own answer when it cannot name one");
    c.header.m_nLayers = 0;
    c.chunk.m_layers = c.layers;
    Check(EveryCell([&](int row, int col) { return !GroundOf(mine, row, col).ok; }),
          "native, a header count of 0: no ground type");
    stock::Unstub(off::CMap::GetLoadedArea);
    stock::Unstub(off::WowClientDB_LiquidTypeRec::GetRecord);
    CleanroomQuery();
}
