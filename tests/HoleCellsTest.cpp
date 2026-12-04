// SPDX-License-Identifier: GPL-3.0-or-later
// The native readers of a cell's holes beside Wow.exe's own: the same on 4x4 masks, each 8x8 hole its own cell.

#include "Check.hpp"
#include "HoleFixture.hpp"
#include "StockImage.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/WowClientDB.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    namespace native = wxl_modern_adt::native;
    using namespace wxl_modern_adt::client;
    using test::Check;
    using test::Chunk;
    using test::kCell;
    using test::kHighRes;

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

    Hit Ray(RayFn fn, Chunk& c, int row, int col)
    {
        C3Ray ray{};
        ray.origin = {-(row + 0.3f) * kCell, -(col + 0.6f) * kCell, 100.0f};
        ray.dir = {0.0f, 0.0f, -1.0f};
        float t = 1e30f;
        const int32_t hit = fn(&c.chunk, nullptr, col, row, ray, &t);
        return {hit, t};
    }

    void Rays()
    {
        const auto mine = &native::CMapChunk_Intersect_007D8730;
        const auto theirs = reinterpret_cast<RayFn>(off::CMapChunk::Intersect);
        static Chunk c;
        Hit clear[8][8];
        int hits = 0;
        c.LowRes(0);
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                hits += (clear[row][col] = Ray(theirs, c, row, col)).hit != 0;
        Check(hits == 64, "Intersect (ray), Wow.exe's own: every cell of a solid chunk is hit");
        Check(OverMasks(c, [&] {
                  for (int row = 0; row < 8; ++row)
                      for (int col = 0; col < 8; ++col)
                          if (!(Ray(mine, c, row, col) == Ray(theirs, c, row, col)))
                              return false;
                  return true;
              }),
              "Intersect (ray) without high-res holes: the same as Wow.exe's for 4x4 masks, every cell");
        c.HighRes(kHighRes, 0x0001);
        bool same = true;
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                same &= Chunk::Bit(kHighRes, row, col) ? Ray(mine, c, row, col).hit == 0
                                                       : Ray(mine, c, row, col) == clear[row][col];
        Check(same, "Intersect (ray) with 8x8 holes: each hole cell missed, every other hit as on a solid chunk");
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

    /// Native vs Wow.exe's own over the whole chunk and each cell, then the 8x8 rule cell by cell and whole.
    template <class Fn, class Volume>
    void FacetCase(Fn mine, Fn theirs, Volume* volume, const char* name)
    {
        static Chunk c;
        const CiRect whole{0, 0, 7, 7};
        std::vector<uint8_t> clear[8][8];
        std::vector<uint8_t> clearAll;
        c.LowRes(0);
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                clear[row][col] = FacetsOf(theirs, c, CiRect{row, col, row, col}, volume);
        const size_t solid = FacetsOf(theirs, c, whole, volume).size() / sizeof(CFacet);
        std::string what = std::string(name) + ", Wow.exe's own: facets on a solid chunk";
        Check(solid > 0, what.c_str());
        what = std::string(name) + " without high-res holes: the same facets as Wow.exe's for 4x4 masks";
        Check(OverMasks(c, [&] { return FacetsOf(mine, c, whole, volume) == FacetsOf(theirs, c, whole, volume) &&
                                        FacetsOf(mine, c, CiRect{2, 5, 4, 6}, volume) ==
                                            FacetsOf(theirs, c, CiRect{2, 5, 4, 6}, volume); }),
              what.c_str());
        c.HighRes(kHighRes, 0x0001);
        bool same = true;
        std::vector<uint8_t> expected;
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
            {
                const bool hole = Chunk::Bit(kHighRes, row, col);
                same &= FacetsOf(mine, c, CiRect{row, col, row, col}, volume) ==
                        (hole ? std::vector<uint8_t>{} : clear[row][col]);
                if (!hole)
                    expected.insert(expected.end(), clear[row][col].begin(), clear[row][col].end());
            }
        same &= FacetsOf(mine, c, whole, volume) == expected;
        what = std::string(name) + " with 8x8 holes: no facet in a hole cell, the others as on a solid chunk";
        Check(same, what.c_str());
    }

    void FacetReaders()
    {
        CAaBox box{};
        box.b = {-40.0f, -40.0f, -100.0f};
        box.t = {1.0f, 1.0f, 100.0f};
        FacetCase<BoxFn>(&native::CMapChunk_Intersect_007D8840, reinterpret_cast<BoxFn>(off::CMapChunk::Intersect_7D8840),
                         &box, "Intersect (box)");
        box.b = {-17.0f, -40.0f, -100.0f};
        FacetCase<BoxFn>(&native::CMapChunk_Intersect_007D8840, reinterpret_cast<BoxFn>(off::CMapChunk::Intersect_7D8840),
                         &box, "Intersect (half box)");
        CFrustum frustum{};
        frustum.planes[0].n = {1.0f, 0.0f, 0.0f};
        frustum.planes[0].d = 17.0f;
        FacetCase<FrustumFn>(&native::CMapChunk_Intersect_007D8E00,
                             reinterpret_cast<FrustumFn>(off::CMapChunk::Intersect_7D8E00), &frustum, "Intersect (frustum)");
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

    Tris TrisOf(TriFn fn, Chunk& c, CiRect rect, const CAaBox& box)
    {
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

    void Triangles()
    {
        const auto mine = &native::CMap_GetTriSubchunk;
        const auto theirs = reinterpret_cast<TriFn>(off::CMap::GetTriSubchunk);
        static Chunk c;
        CAaBox box{};
        box.b = {-40.0f, -40.0f, -100.0f};
        box.t = {1.0f, 1.0f, 100.0f};
        const CiRect whole{0, 0, 7, 7};
        c.LowRes(0);
        const Tris clear = TrisOf(theirs, c, whole, box);
        Check(clear.found && clear.indices.size() == 64 * 12, "GetTriSubchunk, Wow.exe's own: 4 triangles a cell on a solid chunk");
        Check(OverMasks(c, [&] { return TrisOf(mine, c, whole, box) == TrisOf(theirs, c, whole, box) &&
                                        TrisOf(mine, c, CiRect{1, 3, 6, 4}, box) == TrisOf(theirs, c, CiRect{1, 3, 6, 4}, box); }),
              "GetTriSubchunk without high-res holes: the same batch and indices as Wow.exe's for 4x4 masks");
        c.HighRes(kHighRes, 0x0001);
        std::vector<uint16_t> expected;
        for (int cell = 0; cell < 64; ++cell)
            if (!Chunk::Bit(kHighRes, cell / 8, cell % 8))
                expected.insert(expected.end(), clear.indices.begin() + cell * 12, clear.indices.begin() + cell * 12 + 12);
        const Tris holed = TrisOf(mine, c, whole, box);
        bool cells = true;
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                cells &= TrisOf(mine, c, CiRect{row, col, row, col}, box).found != Chunk::Bit(kHighRes, row, col);
        Check(holed.found && holed.indices == expected && cells,
              "GetTriSubchunk with 8x8 holes: the triangles of every cell but the holes, none found in a hole alone");
    }

    // --- the ground height in one cell ---

    using HeightFn = bool(__cdecl*)(CMapChunk*, C3Vector&, int32_t, int32_t, float*);
    struct Height
    {
        bool ok;
        float z;
        bool operator==(const Height& o) const { return ok == o.ok && (!ok || std::fabs(z - o.z) <= 1e-3f); }
    };

    Height HeightOf(HeightFn fn, Chunk& c, int row, int col)
    {
        C3Vector pos{c.chunk.m_topLeftCoords.x - (row + 0.3f) * kCell, c.chunk.m_topLeftCoords.y - (col + 0.6f) * kCell, 0.0f};
        float z = -1.0f;
        const bool ok = fn(&c.chunk, pos, 8 * 3 + col, 8 * 5 + row, &z);
        return {ok, z};
    }

    void Heights()
    {
        const auto mine = &native::CMap_GetHeightTerrain;
        const auto theirs = reinterpret_cast<HeightFn>(off::CMap::GetHeightTerrain);
        static Chunk c;
        Height clear[8][8];
        bool all = true;
        c.LowRes(0);
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                all &= (clear[row][col] = HeightOf(theirs, c, row, col)).ok && std::isfinite(clear[row][col].z);
        Check(all, "GetHeightTerrain, Wow.exe's own: a height in every cell of a solid chunk");
        Check(OverMasks(c, [&] {
                  for (int row = 0; row < 8; ++row)
                      for (int col = 0; col < 8; ++col)
                          if (!(HeightOf(mine, c, row, col) == HeightOf(theirs, c, row, col)))
                              return false;
                  return true;
              }),
              "GetHeightTerrain without high-res holes: the same answer as Wow.exe's for 4x4 masks, every cell");
        c.HighRes(kHighRes, 0x0001);
        bool same = true;
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                same &= Chunk::Bit(kHighRes, row, col) ? !HeightOf(mine, c, row, col).ok
                                                       : HeightOf(mine, c, row, col) == clear[row][col];
        Check(same, "GetHeightTerrain with 8x8 holes: no height in a hole cell, the others as on a solid chunk");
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
    Rays();
    FacetReaders();
    Triangles();
    Heights();
    GroundQuery();
    return test::Result();
}
