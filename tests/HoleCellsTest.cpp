// SPDX-License-Identifier: GPL-3.0-or-later
// The client's readers of a cell's holes, patched, beside Wow.exe's own: the same on 4x4 masks, each 8x8 hole its own cell.

#include "Check.hpp"
#include "HoleFixture.hpp"
#include "HolePatchFixture.hpp"
#include "StockImage.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/WowClientDB.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    using namespace wxl_modern_adt::client;
    using test::Check;
    using test::Chunk;
    using test::kCell;
    using test::kHighRes;
    using test::Patched;

    /// Runs `same(chunk)` over 4x4 masks (every 0x111th), true when each run agreed.
    template <class F>
    bool OverMasks(Chunk& c, F&& same)
    {
        for (uint32_t mask = 0; mask < 0x10000; mask += 0x111)
        {
            c.LowRes(static_cast<uint16_t>(mask));
            if (!same())
                return false;
        }
        c.LowRes(0xFFFF);
        return same();
    }

    // --- a ray through one cell ---

    using RayFn = int32_t(__fastcall*)(CMapChunk*, void*, int32_t, int32_t, const C3Ray&, float*);
    struct Hit
    {
        int32_t hit;
        float t;
        bool operator==(const Hit&) const = default;
    };

    /// A ray down through each cell (row * 8 + col).
    std::array<Hit, 64> RayCells(Chunk& c)
    {
        const auto fn = reinterpret_cast<RayFn>(off::CMapChunk::Intersect);
        std::array<Hit, 64> hits{};
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
            {
                C3Ray ray{};
                ray.origin = {-(row + 0.3f) * kCell, -(col + 0.6f) * kCell, 100.0f};
                ray.dir = {0.0f, 0.0f, -1.0f};
                float t = 1e30f;
                const int32_t hit = fn(&c.chunk, nullptr, col, row, ray, &t);
                hits[row * 8 + col] = {hit, t};
            }
        return hits;
    }

    void Rays()
    {
        static Chunk c;
        c.LowRes(0);
        const std::array<Hit, 64> clear = RayCells(c);
        int hits = 0;
        for (const Hit& h : clear)
            hits += h.hit != 0;
        Check(hits == 64, "Intersect (ray), Wow.exe's own: every cell of a solid chunk is hit");
        Check(OverMasks(c, [&] { return Patched([&] { return RayCells(c); }) == RayCells(c); }),
              "Intersect (ray) patched, without high-res holes: the same as Wow.exe's for 4x4 masks, every cell");
        c.HighRes(kHighRes, 0x0001);
        const std::array<Hit, 64> holed = Patched([&] { return RayCells(c); });
        bool same = true;
        for (int cell = 0; cell < 64; ++cell)
            same &= Chunk::Bit(kHighRes, cell / 8, cell % 8) ? holed[cell].hit == 0 : holed[cell] == clear[cell];
        Check(same, "Intersect (ray) patched, with 8x8 holes: each hole cell missed, every other hit as on a solid chunk");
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

    using BoxFn = void(__fastcall*)(CMapChunk*, void*, CiRect*, CAaBox*, TSGrowableArray_CFacet*);
    using FrustumFn = void(__fastcall*)(CMapChunk*, void*, CiRect*, const CFrustum*, TSGrowableArray_CFacet*);

    /// The facets one function gives over a rect of cells.
    template <class Fn, class Volume>
    std::vector<uint8_t> FacetsOf(Fn fn, Chunk& c, CiRect rect, Volume* volume)
    {
        static Facets f;
        f.Reset();
        fn(&c.chunk, nullptr, &rect, volume, &f.array);
        return f.Bytes();
    }

    /// The facets of each cell alone (row * 8 + col), then of the whole chunk (64), then of a rect of a few cells (65).
    template <class Fn, class Volume>
    std::vector<std::vector<uint8_t>> FacetCells(Fn fn, Chunk& c, Volume* volume)
    {
        std::vector<std::vector<uint8_t>> out;
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                out.push_back(FacetsOf(fn, c, CiRect{row, col, row, col}, volume));
        out.push_back(FacetsOf(fn, c, CiRect{0, 0, 7, 7}, volume));
        out.push_back(FacetsOf(fn, c, CiRect{2, 5, 4, 6}, volume));
        return out;
    }

    /// Patched vs Wow.exe's own over each cell, the whole chunk and a rect, then the 8x8 rule cell by cell and whole.
    template <class Fn, class Volume>
    void FacetCase(Fn fn, Volume* volume, const char* name)
    {
        static Chunk c;
        c.LowRes(0);
        const std::vector<std::vector<uint8_t>> clear = FacetCells(fn, c, volume);
        std::string what = std::string(name) + ", Wow.exe's own: facets on a solid chunk";
        Check(!clear[64].empty(), what.c_str());
        what = std::string(name) + " patched, without high-res holes: the same facets as Wow.exe's for 4x4 masks";
        Check(OverMasks(c, [&] { return Patched([&] { return FacetCells(fn, c, volume); }) == FacetCells(fn, c, volume); }),
              what.c_str());
        c.HighRes(kHighRes, 0x0001);
        const std::vector<std::vector<uint8_t>> holed = Patched([&] { return FacetCells(fn, c, volume); });
        bool same = true;
        std::vector<uint8_t> expected;
        for (int cell = 0; cell < 64; ++cell)
        {
            const bool hole = Chunk::Bit(kHighRes, cell / 8, cell % 8);
            same &= holed[cell] == (hole ? std::vector<uint8_t>{} : clear[cell]);
            if (!hole)
                expected.insert(expected.end(), clear[cell].begin(), clear[cell].end());
        }
        same &= holed[64] == expected;
        what = std::string(name) + " patched, with 8x8 holes: no facet in a hole cell, the others as on a solid chunk";
        Check(same, what.c_str());
    }

    void FacetReaders()
    {
        CAaBox box{};
        box.b = {-40.0f, -40.0f, -100.0f};
        box.t = {1.0f, 1.0f, 100.0f};
        FacetCase(reinterpret_cast<BoxFn>(off::CMapChunk::Intersect_7D8840), &box, "Intersect (box)");
        box.b = {-17.0f, -40.0f, -100.0f};
        FacetCase(reinterpret_cast<BoxFn>(off::CMapChunk::Intersect_7D8840), &box, "Intersect (half box)");
        CFrustum frustum{};
        frustum.planes[0].n = {1.0f, 0.0f, 0.0f};
        frustum.planes[0].d = 17.0f;
        FacetCase(reinterpret_cast<FrustumFn>(off::CMapChunk::Intersect_7D8E00), &frustum, "Intersect (frustum)");
    }

    // --- the triangles of the cells in a box ---

    using TriFn = bool(__cdecl*)(CMapChunk*, const CiRect*, const CAaBox*);
    struct Tris
    {
        bool found;
        uint32_t batches, status;
        World::TriData_Batch batch;
        std::vector<uint16_t> indices;
        bool operator==(const Tris& o) const
        {
            return found == o.found && batches == o.batches && status == o.status &&
                   std::memcmp(&batch, &o.batch, sizeof batch) == 0 && indices == o.indices;
        }
    };

    Tris TrisOf(Chunk& c, CiRect rect, const CAaBox& box)
    {
        const auto fn = reinterpret_cast<TriFn>(off::CMap::GetTriSubchunk);
        namespace tri = off::World::TriData;
        *reinterpret_cast<uint32_t*>(tri::nBatches) = 0;
        *reinterpret_cast<uint32_t*>(tri::indexCursor) = 0;
        *reinterpret_cast<uint32_t*>(tri::matrixPoolCount) = 0;
        *reinterpret_cast<uint32_t*>(tri::statusFlags) = 0;
        auto* batches = reinterpret_cast<World::TriData_Batch*>(tri::batches);
        std::memset(batches, 0, sizeof *batches);
        Tris out{};
        out.found = fn(&c.chunk, &rect, &box);
        out.batches = *reinterpret_cast<uint32_t*>(tri::nBatches);
        out.status = *reinterpret_cast<uint32_t*>(tri::statusFlags);
        out.batch = batches[0];
        const auto* pool = reinterpret_cast<const uint16_t*>(tri::indexPool);
        out.indices.assign(pool, pool + (out.batches ? batches[0].m_indexCount : 0));
        return out;
    }

    /// The triangles of the whole chunk, of a rect of a few cells, then of each cell alone (2 + row * 8 + col).
    std::vector<Tris> TriCells(Chunk& c, const CAaBox& box)
    {
        std::vector<Tris> out{TrisOf(c, CiRect{0, 0, 7, 7}, box), TrisOf(c, CiRect{1, 3, 6, 4}, box)};
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                out.push_back(TrisOf(c, CiRect{row, col, row, col}, box));
        return out;
    }

    void Triangles()
    {
        static Chunk c;
        CAaBox box{};
        box.b = {-40.0f, -40.0f, -100.0f};
        box.t = {1.0f, 1.0f, 100.0f};
        c.LowRes(0);
        const Tris clear = TrisOf(c, CiRect{0, 0, 7, 7}, box);
        Check(clear.found && clear.indices.size() == 64 * 12, "GetTriSubchunk, Wow.exe's own: 4 triangles a cell on a solid chunk");
        Check(OverMasks(c, [&] { return Patched([&] { return TriCells(c, box); }) == TriCells(c, box); }),
              "GetTriSubchunk patched, without high-res holes: the same batch and indices as Wow.exe's for 4x4 masks");
        c.HighRes(kHighRes, 0x0001);
        std::vector<uint16_t> expected;
        for (int cell = 0; cell < 64; ++cell)
            if (!Chunk::Bit(kHighRes, cell / 8, cell % 8))
                expected.insert(expected.end(), clear.indices.begin() + cell * 12, clear.indices.begin() + cell * 12 + 12);
        const std::vector<Tris> holed = Patched([&] { return TriCells(c, box); });
        bool cells = true;
        for (int cell = 0; cell < 64; ++cell)
            cells &= holed[2 + cell].found != Chunk::Bit(kHighRes, cell / 8, cell % 8);
        Check(holed[0].found && holed[0].indices == expected && cells,
              "GetTriSubchunk patched, with 8x8 holes: the triangles of every cell but the holes, none found in a hole alone");
    }

    // --- the ground height in one cell ---

    using HeightFn = bool(__cdecl*)(CMapChunk*, C3Vector&, int32_t, int32_t, float*);
    struct Height
    {
        bool ok;
        float z;
        bool operator==(const Height& o) const { return ok == o.ok && (!ok || std::fabs(z - o.z) <= 1e-3f); }
    };

    /// The height in each cell (row * 8 + col).
    std::array<Height, 64> HeightCells(Chunk& c)
    {
        const auto fn = reinterpret_cast<HeightFn>(off::CMap::GetHeightTerrain);
        std::array<Height, 64> out{};
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
            {
                C3Vector pos{c.chunk.m_topLeftCoords.x - (row + 0.3f) * kCell, c.chunk.m_topLeftCoords.y - (col + 0.6f) * kCell, 0.0f};
                float z = -1.0f;
                const bool ok = fn(&c.chunk, pos, 8 * 3 + col, 8 * 5 + row, &z);
                out[row * 8 + col] = {ok, z};
            }
        return out;
    }

    void Heights()
    {
        static Chunk c;
        c.LowRes(0);
        const std::array<Height, 64> clear = HeightCells(c);
        bool all = true;
        for (const Height& h : clear)
            all &= h.ok && std::isfinite(h.z);
        Check(all, "GetHeightTerrain, Wow.exe's own: a height in every cell of a solid chunk");
        Check(OverMasks(c, [&] { return Patched([&] { return HeightCells(c); }) == HeightCells(c); }),
              "GetHeightTerrain patched, without high-res holes: the same answer as Wow.exe's for 4x4 masks, every cell");
        c.HighRes(kHighRes, 0x0001);
        const std::array<Height, 64> holed = Patched([&] { return HeightCells(c); });
        bool same = true;
        for (int cell = 0; cell < 64; ++cell)
            same &= Chunk::Bit(kHighRes, cell / 8, cell % 8) ? !holed[cell].ok : holed[cell] == clear[cell];
        Check(same, "GetHeightTerrain patched, with 8x8 holes: no height in a hole cell, the others as on a solid chunk");
    }
}

void GroundQuery();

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
        Check(false, why.c_str());
        return test::Result();
    }
    // The client's vertex grid and sub-cell corners, as its start-up builds them; the plain (not SSE) plane path.
    reinterpret_cast<void(__cdecl*)()>(off::CMapChunk::InitializeVertexGrid)();
    auto* corners = reinterpret_cast<C3Vector*>(off::CMap::s_subchunkCoords);
    corners[0] = {0.0f, 0.0f, 0.0f};
    corners[1] = {0.0f, -kCell, 0.0f};
    corners[2] = {-kCell, -kCell, 0.0f};
    corners[3] = {-kCell, 0.0f, 0.0f};
    corners[4] = {-kCell / 2, -kCell / 2, 0.0f};
    *reinterpret_cast<int32_t*>(off::CMap::s_useSSE) = 0;
    Check(test::PatchHoles(false), "the client's six per-cell hole windows hold the bytes the patches expect");
    Rays();
    FacetReaders();
    Triangles();
    Heights();
    GroundQuery();
    return test::Result();
}
