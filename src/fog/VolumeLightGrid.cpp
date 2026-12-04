// SPDX-License-Identifier: GPL-3.0-or-later
// The map's point lights summed into the volumetric fog's grid (see VolumeLightGrid.hpp).

#include "fog/VolumeLightGrid.hpp"

#include "maplight/MapLights.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wxl_modern_adt::fog
{
    namespace
    {
        using G = LightGrid;
        constexpr int32_t kDims[3] = {static_cast<int32_t>(G::kX), static_cast<int32_t>(G::kY), static_cast<int32_t>(G::kZ)};
        constexpr size_t kCells = static_cast<size_t>(G::kX) * G::kY * G::kZ;

        /// LampLevel with the lamp's terms made once (Attenuate, LampMinRadius): the same operations, in the same order.
        float LevelAt(const maplight::Attenuation& a, float r, float end, float distance)
        {
            if (distance >= end)
                return 0.0f;
            const float level = 1.0f / (a.constant + a.quadratic * (distance * distance + r * r));
            const float x = std::clamp((distance - 0.75f * end) / (0.25f * end), 0.0f, 1.0f);
            return level * (1.0f - x * x * (3.0f - 2.0f * x));
        }

        /// A box of the grid's cells, both ends in.
        struct Region
        {
            int32_t lo[3], hi[3];
        };

        /// Every lamp's level added to the cells of `regions` (disjoint), lamp by lamp in the list's order, so a cell's sum
        /// is made in the order a whole build makes it; the lamps reaching the grid (any of its cells) counted.
        uint32_t Accumulate(const std::vector<PointLightDef>& lights, float softness, const float (&origin)[3], float* sum,
                            const Region* regions, int count)
        {
            uint32_t reaching = 0;
            for (const PointLightDef& l : lights) {
                const float end = l.attenuationEnd;
                if (!(end > 0.0f) || !(l.intensity > 0.0f) || !std::isfinite(end))
                    continue;
                int32_t lo[3], hi[3];
                bool inside = true;
                for (int a = 0; a < 3; ++a) {
                    lo[a] = std::max(0, static_cast<int32_t>(std::floor((l.position[a] - end - origin[a]) / G::kCell)));
                    hi[a] = std::min(kDims[a] - 1, static_cast<int32_t>(std::floor((l.position[a] + end - origin[a]) / G::kCell)));
                    inside = inside && lo[a] <= hi[a];
                }
                if (!inside)
                    continue;
                ++reaching;
                const float colour[3] = {l.colour[0] * l.intensity, l.colour[1] * l.intensity, l.colour[2] * l.intensity};
                const maplight::Attenuation terms = maplight::Attenuate(l.attenuationStart, end);
                const float r = LampMinRadius(end, softness);
                const float end2 = end * end;
                maplight::Cone cone;
                cone.direction = {l.direction[0], l.direction[1], l.direction[2]};
                cone.cosInner = l.cosInner, cone.cosOuter = l.cosOuter;
                for (int k = 0; k < count; ++k) {
                    const Region& g = regions[k];
                    int32_t b[3], t[3];
                    bool any = true;
                    for (int a = 0; a < 3; ++a) {
                        b[a] = std::max(lo[a], g.lo[a]);
                        t[a] = std::min(hi[a], g.hi[a]);
                        any = any && b[a] <= t[a];
                    }
                    if (!any)
                        continue;
                    for (int32_t z = b[2]; z <= t[2]; ++z) {
                        const float dz = origin[2] + (z + 0.5f) * G::kCell - l.position[2];
                        for (int32_t y = b[1]; y <= t[1]; ++y) {
                            const float dy = origin[1] + (y + 0.5f) * G::kCell - l.position[1];
                            float* s = &sum[((static_cast<size_t>(z) * G::kY + y) * G::kX + b[0]) * 3];
                            for (int32_t x = b[0]; x <= t[0]; ++x, s += 3) {
                                const float dx = origin[0] + (x + 0.5f) * G::kCell - l.position[0];
                                const float d2 = dx * dx + dy * dy + dz * dz;
                                // Past the reach the level is 0 (LampLevel's distance >= end, the window's end): no sqrt.
                                if (d2 >= end2)
                                    continue;
                                float level = LevelAt(terms, r, end, std::sqrt(d2));
                                if (level > 0.0f && l.spot)
                                    level *= maplight::ConeFactor(cone, {dx, dy, dz}); // dx: the cell less the light
                                if (level <= 0.0f)
                                    continue;
                                s[0] += colour[0] * level, s[1] += colour[1] * level, s[2] += colour[2] * level;
                            }
                        }
                    }
                }
            }
            return reaching;
        }

        /// The texels of the cells of `regions` from their sums, and the peak over every sum.
        void Pack(LightGrid& grid, const Region* regions, int count)
        {
            grid.texels.resize(kCells);
            const float* sum = grid.sums.data();
            for (int k = 0; k < count; ++k) {
                const Region& g = regions[k];
                for (int32_t z = g.lo[2]; z <= g.hi[2]; ++z)
                    for (int32_t y = g.lo[1]; y <= g.hi[1]; ++y)
                        for (int32_t x = g.lo[0]; x <= g.hi[0]; ++x) {
                            const size_t i = (static_cast<size_t>(z) * G::kY + y) * G::kX + x;
                            uint32_t bytes[3];
                            for (int c = 0; c < 3; ++c)
                                bytes[c] = static_cast<uint32_t>(std::clamp(sum[i * 3 + c] / G::kRange, 0.0f, 1.0f) * 255.0f + 0.5f);
                            grid.texels[i] = 0xFF000000u | (bytes[0] << 16) | (bytes[1] << 8) | bytes[2];
                        }
            }
            float peak = 0.0f;
            for (size_t i = 0; i < kCells * 3; ++i)
                peak = std::max(peak, sum[i]);
            grid.peak = peak;
        }
    }

    float LampMinRadius(float end, float softness)
    {
        return kLampMinRadius + std::clamp(softness, 0.0f, 1.0f) * 0.5f * std::max(end, 0.0f);
    }

    float LampLevel(const PointLightDef& light, float distance, float softness)
    {
        const float end = light.attenuationEnd;
        if (!(end > 0.0f))
            return 0.0f;
        return LevelAt(maplight::Attenuate(light.attenuationStart, end), LampMinRadius(end, softness), end, distance);
    }

    bool BuildLightGrid(const std::vector<PointLightDef>& lights, uint32_t source, const float (&camera)[3], float softness, LightGrid& grid,
                        bool shift)
    {
        int32_t cell[3];
        for (int a = 0; a < 3; ++a)
            cell[a] = static_cast<int32_t>(std::floor(camera[a] / G::kCell));
        if (cell[0] == grid.cell[0] && cell[1] == grid.cell[1] && cell[2] == grid.cell[2] && softness == grid.softness &&
            source == grid.source && !grid.texels.empty())
            return false;

        // The move in cells; a shifted build when the grids share cells and nothing else changed.
        int32_t d[3] = {};
        bool shifted = shift && softness == grid.softness && source == grid.source && !grid.texels.empty() && grid.sums.size() == kCells * 3;
        for (int a = 0; a < 3 && shifted; ++a) {
            const int64_t m = static_cast<int64_t>(cell[a]) - grid.cell[a];
            shifted = m > -kDims[a] && m < kDims[a];
            d[a] = static_cast<int32_t>(m);
        }

        for (int a = 0; a < 3; ++a) {
            grid.cell[a] = cell[a];
            grid.origin[a] = static_cast<float>(cell[a] - kDims[a] / 2) * G::kCell;
        }
        grid.softness = softness;
        grid.source = source;
        grid.shifted = shifted;

        if (!shifted) {
            grid.sums.assign(kCells * 3, 0.0f);
            const Region all{{0, 0, 0}, {kDims[0] - 1, kDims[1] - 1, kDims[2] - 1}};
            grid.lights = Accumulate(lights, softness, grid.origin, grid.sums.data(), &all, 1);
            Pack(grid, &all, 1);
        } else {
            // A new cell i was the old cell i + d: the cells both share, [kept.lo, kept.hi] on each axis, are copied.
            Region kept;
            for (int a = 0; a < 3; ++a) {
                kept.lo[a] = std::max(0, -d[a]);
                kept.hi[a] = std::min(kDims[a] - 1, kDims[a] - 1 - d[a]);
            }
            // Their sums and their texels (a texel is its sum's alone).
            grid.spare.assign(kCells * 3, 0.0f);
            grid.spareTexels.resize(kCells);
            const size_t run = static_cast<size_t>(kept.hi[0] - kept.lo[0] + 1);
            for (int32_t z = kept.lo[2]; z <= kept.hi[2]; ++z)
                for (int32_t y = kept.lo[1]; y <= kept.hi[1]; ++y) {
                    const size_t to = (static_cast<size_t>(z) * G::kY + y) * G::kX + kept.lo[0];
                    const size_t from = (static_cast<size_t>(z + d[2]) * G::kY + (y + d[1])) * G::kX + (kept.lo[0] + d[0]);
                    std::memcpy(&grid.spare[to * 3], &grid.sums[from * 3], run * 3 * sizeof(float));
                    std::memcpy(&grid.spareTexels[to], &grid.texels[from], run * sizeof(uint32_t));
                }
            grid.sums.swap(grid.spare);
            grid.texels.swap(grid.spareTexels);
            // The new cells, in three disjoint slabs: x outside the kept span; then y outside it (x in); then z (x, y in).
            Region slabs[3];
            int count = 0;
            for (int a = 0; a < 3; ++a) {
                if (d[a] == 0)
                    continue;
                Region s;
                for (int b = 0; b < 3; ++b) {
                    s.lo[b] = b < a ? kept.lo[b] : 0;
                    s.hi[b] = b < a ? kept.hi[b] : kDims[b] - 1;
                }
                s.lo[a] = d[a] > 0 ? kDims[a] - d[a] : 0;
                s.hi[a] = d[a] > 0 ? kDims[a] - 1 : -d[a] - 1;
                slabs[count++] = s;
            }
            grid.lights = Accumulate(lights, softness, grid.origin, grid.sums.data(), slabs, count);
            Pack(grid, slabs, count);
        }
        ++grid.version;
        return true;
    }
}
