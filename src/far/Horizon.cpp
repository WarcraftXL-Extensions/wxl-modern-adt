// SPDX-License-Identifier: GPL-3.0-or-later
// A map's far map objects for the horizon, and its occlusion heights.

#include "far/Horizon.hpp"

#include "wxl/formats/Chunks.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wxl_modern_adt::distance
{
    using wxl::formats::Chunk;
    using wxl::formats::Chunks;
    using wxl::formats::Tag;

    uint32_t HorizonIndex::AddTile(uint16_t x, uint16_t y, const FarSet& set, const std::unordered_set<uint32_t>& skip)
    {
        uint32_t added = 0;
        if (set.mapObjBounds.size() != set.mapObjs.size())
            return 0;
        for (size_t i = 0; i < set.mapObjs.size(); ++i)
        {
            const FarMapObjRecord& r = set.mapObjs[i];
            if (skip.count(r.uniqueId))
            {
                ++lowDetail;
                continue;
            }
            if (!m_ids.insert(r.uniqueId).second)
            {
                ++repeated;
                continue;
            }
            const uint8_t bits = i < set.mapObjLodBits.size() ? set.mapObjLodBits[i] : 0;
            m_objects.push_back({r, set.mapObjBounds[i], x, y, bits});
            ++added;
        }
        return added;
    }

    void HorizonIndex::Clear()
    {
        m_objects.clear();
        m_objects.shrink_to_fit();
        m_ids.clear();
        repeated = lowDetail = 0;
    }

    std::vector<Candidate> SelectHorizon(std::span<const FarObject> objects, const float (&camera)[3], float farZ,
                                         float horizonFar, const Rules& rules, std::vector<uint8_t>& listed, uint32_t max,
                                         std::span<const uint8_t> excluded)
    {
        listed.resize(objects.size(), 0);
        View v;
        std::memcpy(v.camera, camera, sizeof v.camera);
        std::memcpy(v.player, camera, sizeof v.player);
        std::vector<Candidate> out;
        for (uint32_t i = 0; i < objects.size(); ++i)
        {
            if (i < excluded.size() && excluded[i])
                continue;
            const float d = BoxDistance(objects[i].bounds.box, v);
            if (OnHorizon(listed[i] != 0, objects[i].bounds.radius, d, farZ, horizonFar, rules))
                out.push_back({i, d});
        }
        if (out.size() > max)
        {
            auto larger = [&](const Candidate& a, const Candidate& b) {
                return objects[a.index].bounds.radius * b.distance > objects[b.index].bounds.radius * a.distance;
            };
            std::nth_element(out.begin(), out.begin() + max, out.end(), larger);
            out.resize(max);
        }
        std::sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
        std::fill(listed.begin(), listed.end(), 0);
        for (const Candidate& c : out)
            listed[c.index] = 1;
        return out;
    }

    bool OccHeights::Read(std::span<const uint8_t> file)
    {
        Chunk maoi, maoh;
        const Chunks chunks(file);
        if (!chunks.Find(Tag("MAOI"), maoi) || !chunks.Find(Tag("MAOH"), maoh))
            return false;
        constexpr uint32_t kTileBytes = 17 * 17 * 2;
        for (size_t at = 0; at + 12 <= maoi.Size(); at += 12)
        {
            uint16_t x, y;
            uint32_t offset, size;
            std::memcpy(&x, maoi.data.data() + at, 2);
            std::memcpy(&y, maoi.data.data() + at + 2, 2);
            std::memcpy(&offset, maoi.data.data() + at + 4, 4);
            std::memcpy(&size, maoi.data.data() + at + 8, 4);
            if (x >= 64 || y >= 64 || size != kTileBytes || offset > maoh.Size() || maoh.Size() - offset < size)
            {
                ++skipped;
                continue;
            }
            m_at[64u * y + x] = static_cast<uint32_t>(m_heights.size());
            m_heights.resize(m_heights.size() + 289);
            std::memcpy(m_heights.data() + m_heights.size() - 289, maoh.data.data() + offset, kTileBytes);
            ++m_tiles;
        }
        return m_tiles != 0;
    }

    const int16_t* OccHeights::Tile(uint32_t x, uint32_t y) const
    {
        const auto at = m_at.find(64u * y + x);
        return at == m_at.end() ? nullptr : m_heights.data() + at->second;
    }

    void TileReach(uint32_t x, uint32_t y, const float (&camera)[3], float& nearest, float& farthest)
    {
        // Tile x spans world y, tile y world x, each from the map's centre downwards.
        const float hiX = kMapCenter - kTileSize * y, loX = hiX - kTileSize;
        const float hiY = kMapCenter - kTileSize * x, loY = hiY - kTileSize;
        const float dx = camera[0] < loX ? loX - camera[0] : camera[0] > hiX ? camera[0] - hiX : 0.0f;
        const float dy = camera[1] < loY ? loY - camera[1] : camera[1] > hiY ? camera[1] - hiY : 0.0f;
        nearest = std::sqrt(dx * dx + dy * dy);
        const float fx = std::fmax(std::fabs(camera[0] - loX), std::fabs(camera[0] - hiX));
        const float fy = std::fmax(std::fabs(camera[1] - loY), std::fabs(camera[1] - hiY));
        farthest = std::sqrt(fx * fx + fy * fy);
    }

    void Ridge(const int16_t* heights, uint32_t x, uint32_t y, const float (&camera)[3], float (&points)[17][3])
    {
        constexpr float kStep = kTileSize / 16.0f;
        const float topX = kMapCenter - kTileSize * y, topY = kMapCenter - kTileSize * x;
        const float dx = std::fabs(topX - kTileSize * 0.5f - camera[0]), dy = std::fabs(topY - kTileSize * 0.5f - camera[1]);
        // Looking mostly along world x: rows (fixed file z, along world y) lie across the line of sight.
        const bool rows = dx >= dy;
        int best = 0;
        double bestSum = -1e30;
        for (int line = 0; line < 17; ++line)
        {
            double sum = 0.0;
            for (int k = 0; k < 17; ++k)
                sum += rows ? heights[line * 17 + k] : heights[k * 17 + line];
            if (sum > bestSum)
                bestSum = sum, best = line;
        }
        for (int k = 0; k < 17; ++k)
        {
            const int i = rows ? best : k, j = rows ? k : best;
            points[k][0] = topX - kStep * i;
            points[k][1] = topY - kStep * j;
            points[k][2] = heights[i * 17 + j];
        }
    }
}
