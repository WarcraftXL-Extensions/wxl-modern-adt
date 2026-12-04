// SPDX-License-Identifier: GPL-3.0-or-later
// The retail map lights: the client's light grid and the terrain's lights on made-up lights.

#include "MapLightsFixture.hpp"

#include <cmath>
#include <cstdint>
#include <set>
#include <vector>

namespace maplight_test
{
    namespace
    {
        uint32_t g_seed = 12345;
        float Random(float lo, float hi)
        {
            g_seed = g_seed * 1664525u + 1013904223u;
            return lo + (hi - lo) * static_cast<float>(g_seed >> 8) / static_cast<float>(1u << 24);
        }
    }

    void Grid()
    {
        Check(GridCell(0.0f, 0.0f) == 0 && GridCell(19.9f, 0.0f) == 0 && GridCell(20.0f, 0.0f) == 1 && GridCell(0.0f, 20.0f) == 64 &&
                  GridCell(-0.1f, 0.0f) == 63 && GridCell(1280.0f, 0.0f) == 0 && GridCell(0.0f, -1279.0f) == 0 && GridCell(0.0f, -20.5f) == 62 * 64,
              "the client's grid: 20-yard cells, y * 64 + x, wrapped every 1280 yards");
        const CellRange point = ClientRange(105.0f, -33.0f, 0.0f);
        Check(point.minX == 4 && point.maxX == 5 && point.minY == -3 && point.maxY == -2,
              "a model's sphere (radius 0): its cell and the nearer neighbour on each axis, as SelectLights reads them");
        const CellRange big = ClientRange(0.0f, 0.0f, 100.0f);
        Check(big.minX == -6 && big.maxX == 5 && big.minY == -6 && big.maxY == 5, "a group's sphere: every cell it covers, widened by half a cell");
        Check(ClientRange(NAN, 0.0f, 1.0f).maxX < ClientRange(NAN, 0.0f, 1.0f).minX, "no sphere, no cells");

        // Every light of the cells SelectLights reads, once, and none of another cell; a light 1280 yards away (the same
        // cell for the client's wrapped grid) never.
        std::vector<Vec3> lights;
        for (int i = 0; i < 3000; ++i)
            lights.push_back({Random(-1600.0f, 1500.0f), Random(-1100.0f, 1500.0f), 0.0f});
        lights.push_back({200.0f, 200.0f, 0.0f});
        lights.push_back({200.0f + kGridWrap, 200.0f, 0.0f});
        LightGrid grid;
        grid.Build(lights);
        bool exact = true, once = true;
        for (int q = 0; q < 400; ++q)
        {
            const float cx = Random(-1700.0f, 1600.0f), cy = Random(-1200.0f, 1600.0f), r = q % 4 ? Random(0.0f, 30.0f) : Random(0.0f, 600.0f);
            const CellRange range = ClientRange(cx, cy, r);
            std::vector<int> seen(lights.size(), 0);
            grid.Query(range, [&](uint32_t i) { ++seen[i]; });
            for (size_t i = 0; i < lights.size(); ++i)
            {
                const int64_t x = Cell20(lights[i].x), y = Cell20(lights[i].y);
                const bool in = x >= range.minX && x <= range.maxX && y >= range.minY && y <= range.maxY;
                exact &= (seen[i] != 0) == in;
                once &= seen[i] <= 1;
            }
        }
        Check(grid.Shift() == 0 && exact && once, "the grid gives exactly the lights of the cells SelectLights reads, once each");
        std::vector<int> seen(lights.size(), 0);
        grid.Query(ClientRange(205.0f, 205.0f, 0.0f), [&](uint32_t i) { ++seen[i]; });
        Check(seen[lights.size() - 2] == 1 && seen[lights.size() - 1] == 0, "not wrapped: a light 1280 yards away is not given");

        // A map's lights spanning more than kGridMaxSide cells: coarser cells, a superset (AddLight keeps the nearest).
        std::vector<Vec3> wide = {{-17000.0f, -17000.0f, 0.0f}, {17000.0f, 17000.0f, 0.0f}, {10.0f, 10.0f, 0.0f}, {70.0f, 10.0f, 0.0f}};
        LightGrid coarse;
        coarse.Build(wide);
        std::vector<int> got(wide.size(), 0);
        coarse.Query(ClientRange(5.0f, 5.0f, 0.0f), [&](uint32_t i) { ++got[i]; });
        Check(coarse.Shift() >= 1 && got[2] == 1 && got[0] == 0 && got[1] == 0, "a wide map: coarser cells, the near light still given, the far ones not");
        int world = 0, frame = 0;
        Check(ForWorld(&world, &world) && !ForWorld(&frame, &world) && !ForWorld(nullptr, &world) && !ForWorld(&world, nullptr),
              "only the world's scene is added to: a model frame's scene, or none, is passed through");
        int a = 1, b = 0, c = 2, d = 0;
        int* kept[4] = {&a, &b, &c, &d};
        float dist[4] = {1.0f, 2.0f, 3.0f, 4.0f};
        const uint32_t left = Without(kept, dist, 4u, [](const int* l) { return *l == 0; });
        Check(left == 2 && kept[0] == &a && kept[1] == &c && dist[0] == 1.0f && dist[1] == 3.0f,
              "the client's black lights given up, the others kept nearest first with their distances");
        LightGrid none;
        none.Build({});
        int calls = 0;
        none.Query(ClientRange(0.0f, 0.0f, 10.0f), [&](uint32_t) { ++calls; });
        Check(none.Empty() && calls == 0, "no lights, nothing given");
    }

    /// The terrain's lights (MapLightTerrainVS): a light reaching a vertex on the edge of two chunks is given to both.
    void TerrainEdges()
    {
        uint32_t seed = 12345u;
        auto unit = [&]() { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.0f; };
        std::vector<Vec3> at;
        std::vector<float> ends;
        for (int i = 0; i < 400; ++i) {
            at.push_back({unit() * 400.0f, unit() * 400.0f, unit() * 40.0f});
            ends.push_back(3.0f + unit() * 85.0f);
        }
        ReachGrid grid;
        grid.Build(at, ends);
        const float side = 100.0f / 3.0f;
        uint32_t points = 0, missed = 0, reached = 0;
        for (int c = 0; c < 200; ++c) {
            // Two chunks side by side on x, each its ground box (heights from z - 4 to z + 4, the second up to 60 yards
            // higher: a slope), the lights offered by the grid over the box's square, kept when they reach the box.
            const float x0 = 50.0f + unit() * 300.0f, y0 = 50.0f + unit() * 300.0f, z = 10.0f + unit() * 20.0f;
            const Box a{{x0, y0, z - 4.0f}, {x0 + side, y0 + side, z + 4.0f}};
            const Box b{{x0 + side, y0, z - 4.0f}, {x0 + 2 * side, y0 + side, z + 4.0f + unit() * 60.0f}};
            auto gather = [&](const Box& box) {
                const Vec3 centre{(box.b.x + box.t.x) * 0.5f, (box.b.y + box.t.y) * 0.5f, (box.b.z + box.t.z) * 0.5f};
                std::set<uint32_t> out;
                grid.Query(centre, std::max(box.t.x - box.b.x, box.t.y - box.b.y) * 0.5f, [&](uint32_t i) {
                    if (ReachesBox(at[i], ends[i], box))
                        out.insert(i);
                });
                return out;
            };
            const std::set<uint32_t> ga = gather(a), gb = gather(b);
            for (int k = 0; k <= 16; ++k) {
                const Vec3 v{x0 + side, y0 + side * k / 16.0f, z + (unit() - 0.5f) * 8.0f};
                ++points;
                for (uint32_t i = 0; i < at.size(); ++i) {
                    const float dx = at[i].x - v.x, dy = at[i].y - v.y, dz = at[i].z - v.z;
                    if (dx * dx + dy * dy + dz * dz >= ends[i] * ends[i])
                        continue;
                    ++reached;
                    missed += (ga.count(i) && gb.count(i)) ? 0 : 1;
                }
            }
        }
        std::printf("terrain edges: %u shared vertices, %u (light, vertex) pairs within reach, %u missing on a side\n", points, reached, missed);
        Check(reached > 0 && missed == 0, "terrain: a light reaching a shared vertex is given to both chunks");

        float rows[12];
        TerrainLightRows(rows, {110.0f, 220.0f, 30.0f}, {100.0f, 200.0f, 10.0f}, 20.0f, {0.5f, 0.25f, 0.125f}, {0.25f, 0.0f, 0.05f});
        Check(rows[0] == 10.0f && rows[1] == 20.0f && rows[2] == 20.0f && rows[3] == 0.2f,
              "terrain rows: position less the camera's, 4 / end");
        Check(rows[4] == 0.5f && rows[6] == 0.125f && rows[8] == 0.25f && rows[10] == 0.05f, "terrain rows: colour, terms");

        // wxl.maplight's four rows: the same three, then a point's zero cone or a spot's.
        float four[16];
        LightRows(four, {110.0f, 220.0f, 30.0f}, {100.0f, 200.0f, 10.0f}, 20.0f, {0.5f, 0.25f, 0.125f}, {0.25f, 0.0f, 0.05f}, nullptr);
        Check(four[0] == 10.0f && four[3] == 0.2f && four[4] == 0.5f && four[7] == 0.0f && four[8] == 0.25f && four[12] == 0.0f &&
                  four[15] == 0.0f,
              "service rows: a point's three rows, its cone zero");
        const Cone cone{{0.0f, 0.0f, -1.0f}, 0.9f, 0.5f};
        LightRows(four, {110.0f, 220.0f, 30.0f}, {100.0f, 200.0f, 10.0f}, 20.0f, {0.5f, 0.25f, 0.125f}, {0.25f, 0.0f, 0.05f}, &cone);
        Check(four[7] == 0.9f && four[14] == -1.0f && four[15] == 0.5f, "service rows: a spot's inner cosine, direction, outer cosine");

        // Spots: +Z turned by Rz Ry Rx; 2706's usual (pi, 0, pi) points at the ground; the angles whole openings.
        Record spot;
        spot.spot = true;
        spot.rotation = {3.14159265f, 0.0f, 3.14159265f};
        spot.innerAngle = 1.0471976f; // 60 degrees: 30 a side
        spot.outerAngle = 2.0943951f; // 120 degrees: 60 a side
        const Cone down = SpotCone(spot);
        Check(std::fabs(down.direction.z + 1.0f) < 1e-5f && std::fabs(down.direction.x) < 1e-5f && std::fabs(down.direction.y) < 1e-5f,
              "spots: rotation (pi, 0, pi) shines down");
        Check(std::fabs(down.cosInner - 0.8660254f) < 1e-5f && std::fabs(down.cosOuter - 0.5f) < 1e-5f, "spots: the half angles' cosines");
        spot.rotation = {0.0f, 0.0f, 0.0f};
        Check(std::fabs(SpotCone(spot).direction.z - 1.0f) < 1e-6f, "spots: no rotation shines up (+Z)");
        spot.rotation = {0.0f, 1.5707963f, 0.0f};
        Check(std::fabs(SpotCone(spot).direction.x - 1.0f) < 1e-5f, "spots: y a quarter turn tilts +Z to +X");
        Check(ConeFactor(down, {0, 0, -10}) == 1.0f && ConeFactor(down, {10, 0, 0}) == 0.0f, "spots: whole within, nothing past");
        const float mid = ConeFactor(down, {7.0710678f, 0, -7.0710678f});
        Check(mid > 0.0f && mid < 1.0f, "spots: between the angles, partly");
        spot.innerAngle = 2.0f, spot.outerAngle = 1.0f;
        const Cone odd = SpotCone(spot);
        Check(odd.cosInner > odd.cosOuter, "spots: an inner angle past the outer one held under it");
    }
}
