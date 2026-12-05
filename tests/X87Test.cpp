// SPDX-License-Identifier: GPL-3.0-or-later
// Float results beside Wow.exe's own, bit for bit, on generated terrain: the client's heights and facets with its hole
// tests patched (the adapters keep its registers and leave the x87 alone), the native ground queries.

#include "HoleFixture.hpp"
#include "HolePatchFixture.hpp"
#include "StockImage.hpp"
#include "X87Fixture.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/WowClientDB.hpp"

#include <array>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    namespace native = wxl_modern_adt::native;
    using namespace wxl_modern_adt::client;
    using test::Chunk;
    using test::kCell;
    using test::x87::Rng;
    using test::x87::Show;
    using test::x87::Steps;
    using test::x87::Tally;

    void UseSse(bool on) { *reinterpret_cast<int32_t*>(off::CMap::s_useSSE) = on ? 1 : 0; }

    /// A chunk anywhere on the map, its heights anywhere a map puts them.
    void Generate(Rng& rng, Chunk& c)
    {
        c.chunk.m_topLeftCoords = {rng.Uniform(-17066.0f, 17066.0f), rng.Uniform(-17066.0f, 17066.0f), rng.Uniform(-500.0f, 500.0f)};
        for (float& h : c.heights)
            h = rng.Uniform(-300.0f, 300.0f);
    }

    std::string Where(const Chunk& c)
    {
        const C3Vector& t = c.chunk.m_topLeftCoords;
        return "chunk at " + Show(t.x) + ", " + Show(t.y) + ", " + Show(t.z) + " (heights from the seed)";
    }

    // --- the ground height in one cell ---

    using HeightFn = bool(__cdecl*)(CMapChunk*, C3Vector&, int32_t, int32_t, float*);

    void Heights(bool sse)
    {
        const auto fn = reinterpret_cast<HeightFn>(off::CMap::GetHeightTerrain);
        UseSse(sse);
        static Chunk c;
        c.LowRes(0);
        Rng rng{sse ? 11u : 12u};
        Tally tally{sse ? "GetHeightTerrain (SSE path)" : "GetHeightTerrain (plane path)"};
        // Sixteen queries a generated chunk, run by Wow.exe's own, then by the patched client.
        struct Query
        {
            C3Vector pos;
            int32_t cellX, cellY;
        };
        struct Height
        {
            bool ok;
            float z;
        };
        for (int i = 0; i < 20000; i += 16)
        {
            Generate(rng, c);
            std::array<Query, 16> queries;
            for (Query& q : queries)
            {
                const int row = rng.Int(0, 7), col = rng.Int(0, 7);
                const C3Vector& t = c.chunk.m_topLeftCoords;
                q.pos = {t.x - (row + rng.Uniform(0.0f, 1.0f)) * kCell, t.y - (col + rng.Uniform(0.0f, 1.0f)) * kCell, 0.0f};
                q.cellX = 8 * rng.Int(0, 15) + col, q.cellY = 8 * rng.Int(0, 15) + row;
            }
            const auto run = [&] {
                std::array<Height, 16> out;
                for (size_t k = 0; k < out.size(); ++k)
                {
                    C3Vector pos = queries[k].pos;
                    out[k].z = -1.0f;
                    out[k].ok = fn(&c.chunk, pos, queries[k].cellX, queries[k].cellY, &out[k].z);
                }
                return out;
            };
            const std::array<Height, 16> theirs = run(), patched = test::Patched(run);
            for (size_t k = 0; k < queries.size(); ++k)
                tally.Add(patched[k].ok == theirs[k].ok && test::x87::Bits(patched[k].z) == test::x87::Bits(theirs[k].z),
                          Where(c) + ", pos " + Show(queries[k].pos.x) + ", " + Show(queries[k].pos.y) + ": Wow.exe " +
                              Show(theirs[k].z) + ", patched " + Show(patched[k].z));
        }
        tally.Report();
    }

    // --- the facets of the cells in a box or a frustum ---

    struct Facets
    {
        CFacet data[320];
        TSGrowableArray_CFacet array;

        void Reset()
        {
            std::memset(this, 0, sizeof *this);
            array.m_alloc = 320;
            array.m_data = data;
        }
        std::vector<uint8_t> Bytes() const
        {
            const auto* p = reinterpret_cast<const uint8_t*>(data);
            return {p, p + array.m_count * sizeof(CFacet)};
        }
    };

    template <class Fn, class Volume>
    std::vector<uint8_t> FacetsOf(Fn fn, Chunk& c, Volume* volume)
    {
        static Facets f;
        f.Reset();
        CiRect whole{0, 0, 7, 7};
        fn(&c.chunk, nullptr, &whole, volume, &f.array);
        return f.Bytes();
    }

    /// The first facet float whose bits differ, told with both values.
    std::string FirstDiffering(const std::vector<uint8_t>& theirs, const std::vector<uint8_t>& patched)
    {
        if (theirs.size() != patched.size())
            return std::to_string(theirs.size() / sizeof(CFacet)) + " facets, patched " + std::to_string(patched.size() / sizeof(CFacet));
        for (size_t at = 0; at + 4 <= theirs.size(); at += 4)
            if (std::memcmp(&theirs[at], &patched[at], 4))
            {
                float a, b;
                std::memcpy(&a, &theirs[at], 4);
                std::memcpy(&b, &patched[at], 4);
                return "facet " + std::to_string(at / sizeof(CFacet)) + " float " + std::to_string(at % sizeof(CFacet) / 4) +
                       ": Wow.exe " + Show(a) + ", patched " + Show(b);
            }
        return {};
    }

    template <class Fn, class Volume>
    void FacetCase(const char* name, Fn fn, Volume* volume, bool sse)
    {
        UseSse(sse);
        static Chunk c;
        c.LowRes(0);
        Rng rng{sse ? 21u : 22u};
        Tally tally{std::string(name) + (sse ? " (SSE path)" : " (plane path)")};
        for (int i = 0; i < 400; ++i)
        {
            Generate(rng, c);
            const std::vector<uint8_t> a = FacetsOf(fn, c, volume);
            const std::vector<uint8_t> b = test::Patched([&] { return FacetsOf(fn, c, volume); });
            tally.Add(!a.empty() && a == b, Where(c) + ", " + FirstDiffering(a, b));
        }
        tally.Report();
    }

    void FacetReaders(bool sse)
    {
        using BoxFn = void(__fastcall*)(CMapChunk*, void*, CiRect*, CAaBox*, TSGrowableArray_CFacet*);
        using FrustumFn = void(__fastcall*)(CMapChunk*, void*, CiRect*, const CFrustum*, TSGrowableArray_CFacet*);
        CAaBox box{};
        box.b = {-40.0f, -40.0f, -1000.0f};
        box.t = {1.0f, 1.0f, 1000.0f};
        FacetCase("Intersect (box)", reinterpret_cast<BoxFn>(off::CMapChunk::Intersect_7D8840), &box, sse);
        CFrustum frustum{};
        frustum.planes[0].n = {1.0f, 0.0f, 0.0f};
        frustum.planes[0].d = 17.0f;
        FacetCase("Intersect (frustum)", reinterpret_cast<FrustumFn>(off::CMapChunk::Intersect_7D8E00), &frustum, sse);
    }

    // --- the ground type under a position ---

    Chunk g_grid[256];
    CMapArea g_area;
    SMAreaHeader g_areaHeader;
    int32_t g_areaX, g_areaY;
    GroundEffectTextureRec g_effect;

    CMapArea* __cdecl FakeLoadedArea(int32_t x, int32_t y) { return g_areaX = x, g_areaY = y, &g_area; }
    GroundEffectTextureRec* __fastcall FakeEffect(void*, void*, int32_t id) { return g_effect.m_sound = id, &g_effect; }

    struct Answer
    {
        bool ok;
        int32_t value, areaX, areaY;
        bool operator==(const Answer&) const = default;
        std::string Text() const
        {
            return std::string(ok ? "yes" : "no") + " " + std::to_string(value) + " area " + std::to_string(areaX) + "," +
                   std::to_string(areaY);
        }
    };

    /// A coordinate a few floats from where `scale` times its distance to the map's corner is whole (a cell
    /// edge), or from the map's edges.
    float NearEdge(Rng& rng, float scale)
    {
        const int kind = rng.Int(0, 9), steps = rng.Int(-3, 3);
        if (kind == 0)
            return Steps(17066.666f, steps);
        if (kind == 1)
            return Steps(-17066.666f, steps);
        const double across = rng.Int(0, static_cast<int>(34133.332f * scale)) / static_cast<double>(scale);
        return Steps(static_cast<float>(17066.666f - across), steps);
    }

    /// `ask(native, pos)` beside Wow.exe's over positions by cell edges in y, in x or both.
    template <class Ask>
    void QueryCase(const char* name, Ask ask, float scale, uint64_t seed)
    {
        Rng rng{seed};
        Tally tally{name};
        for (int i = 0; i < 60000; ++i)
        {
            C3Vector pos{NearEdge(rng, scale), NearEdge(rng, scale), 0.0f};
            if (i % 3 == 1)
                pos.x = rng.Uniform(-17066.0f, 17066.0f);
            else if (i % 3 == 2)
                pos.y = rng.Uniform(-17066.0f, 17066.0f);
            const Answer theirs = ask(false, pos), mine = ask(true, pos);
            tally.Add(theirs == mine, "pos " + Show(pos.x) + ", " + Show(pos.y) + ": Wow.exe " + theirs.Text() + ", native " + mine.Text());
        }
        tally.Report();
    }

    void Queries()
    {
        stock::Stub(off::CMap::GetLoadedArea, reinterpret_cast<const void*>(&FakeLoadedArea));
        stock::Stub(off::WowClientDB_LiquidTypeRec::GetRecord, reinterpret_cast<const void*>(&FakeEffect));
        g_area.m_header = &g_areaHeader;
        for (int k = 0; k < 256; ++k)
        {
            Chunk& c = g_grid[k];
            c.LowRes(0);
            for (int j = 0; j < 4; ++j)
                c.layers[j].m_offectId = 4 * k + j;
            g_area.m_mapChunks[k] = &c.chunk;
        }
        native::g_groundQuery = {true, true};

        using GroundFn = bool(__cdecl*)(C3Vector*, uint32_t*);
        const auto ground = [](bool mine, C3Vector pos) {
            const GroundFn fn = mine ? &native::CMap_QueryGroundTypeTerrain : reinterpret_cast<GroundFn>(off::CMap::QueryGroundTypeTerrain);
            g_areaX = g_areaY = -1;
            uint32_t type = 0xDEAD;
            const bool ok = fn(&pos, &type);
            return Answer{ok, ok ? static_cast<int32_t>(type) : 0, g_areaX, g_areaY};
        };
        QueryCase("QueryGroundTypeTerrain", ground, 0.24f, 32);
        stock::Unstub(off::CMap::GetLoadedArea);
        stock::Unstub(off::WowClientDB_LiquidTypeRec::GetRecord);
    }
}

void X87Placements();

int main(int argc, char** argv)
{
    const char* exe = stock::ExePath(argc, argv);
    if (!exe)
    {
        std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
    {
        test::Check(false, why.c_str());
        return test::Result();
    }
    test::Check(test::x87::WowExeFpu(), "the FPU at 53-bit precision, as Wow.exe's start-up sets it and its device keeps it");
    test::Check(test::PatchHoles(false), "the client's six per-cell hole windows hold the bytes the patches expect");
    // The client's vertex grid and sub-cell corners, as its start-up builds them.
    reinterpret_cast<void(__cdecl*)()>(off::CMapChunk::InitializeVertexGrid)();
    auto* corners = reinterpret_cast<C3Vector*>(off::CMap::s_subchunkCoords);
    corners[0] = {0.0f, 0.0f, 0.0f};
    corners[1] = {0.0f, -kCell, 0.0f};
    corners[2] = {-kCell, -kCell, 0.0f};
    corners[3] = {-kCell, 0.0f, 0.0f};
    corners[4] = {-kCell / 2, -kCell / 2, 0.0f};
    for (bool sse : {true, false})
    {
        Heights(sse);
        FacetReaders(sse);
    }
    Queries();
    X87Placements();
    return test::Result();
}
