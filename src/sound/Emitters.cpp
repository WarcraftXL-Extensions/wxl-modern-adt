// SPDX-License-Identifier: GPL-3.0-or-later
// Retail sound emitters as rows, their rules and their place on the client's map grid.

#include "sound/Emitters.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numeric>
#include <unordered_map>

namespace wxl_modern_adt::sound
{
    namespace
    {
        float AsFloat(uint32_t v) { return std::bit_cast<float>(v); }

        Point ReadPoint(const Rows& rows, uint32_t row, const char* field)
        {
            return {AsFloat(rows.Value(row, field, 0)), AsFloat(rows.Value(row, field, 1)), AsFloat(rows.Value(row, field, 2))};
        }

        // PhaseUseFlags (the phase fields' own flags): 0x1 shown in every phase, 0x2 shown outside its phase. Not confirmed: the
        // meaning the PhaseUseFlags of other tables carry, not checked against a client; 2706's rows hold 0.
        constexpr uint32_t kAlwaysVisible = 0x1;
        constexpr uint32_t kInverse = 0x2;
    }

    Table Read(const Rows& emitters, const Rows* pills)
    {
        Table table;
        const uint32_t count = emitters.Count();
        table.emitters.reserve(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            Emitter e;
            e.id = emitters.Value(i, "ID", 0);
            e.kit = emitters.Value(i, "SoundEntriesID", 0);
            e.map = emitters.ParentId(i);
            e.position = ReadPoint(emitters, i, "Position");
            e.direction = ReadPoint(emitters, i, "Direction");
            e.type = emitters.Value(i, "EmitterType", 0);
            e.phaseId = emitters.Value(i, "PhaseID", 0);
            e.phaseGroupId = emitters.Value(i, "PhaseGroupID", 0);
            e.phaseUseFlags = emitters.Value(i, "PhaseUseFlags", 0);
            e.flags = emitters.Value(i, "Flags", 0);
            e.condition = emitters.Value(i, "WorldStateExpressionID", 0);
            table.emitters.push_back(e);
        }
        if (!pills)
            return table;

        // Each emitter's points, in their order along it.
        struct Pill
        {
            uint32_t emitter, order;
            Point at;
        };
        std::vector<Pill> all;
        all.reserve(pills->Count());
        for (uint32_t i = 0; i < pills->Count(); ++i)
            all.push_back({pills->Value(i, "SoundEmittersID", 0), pills->Value(i, "PointIndex", 0), ReadPoint(*pills, i, "Position")});
        std::stable_sort(all.begin(), all.end(), [](const Pill& a, const Pill& b) {
            return a.emitter != b.emitter ? a.emitter < b.emitter : a.order < b.order;
        });
        std::unordered_map<uint32_t, uint32_t> byId;
        byId.reserve(table.emitters.size());
        for (uint32_t i = 0; i < table.emitters.size(); ++i)
            byId.emplace(table.emitters[i].id, i);
        table.points.reserve(all.size());
        for (size_t i = 0; i < all.size();)
        {
            size_t end = i;
            while (end < all.size() && all[end].emitter == all[i].emitter)
                ++end;
            const auto owner = byId.find(all[i].emitter);
            if (owner != byId.end())
            {
                Emitter& e = table.emitters[owner->second];
                e.firstPoint = static_cast<uint32_t>(table.points.size());
                e.pointCount = static_cast<uint32_t>(end - i);
                for (size_t j = i; j < end; ++j)
                    table.points.push_back(all[j].at);
            }
            i = end;
        }
        return table;
    }

    Skip Rule(const Emitter& e, bool lines)
    {
        // The client is in no retail phase: an emitter of one is heard only when shown everywhere or outside its phase.
        if ((e.phaseId || e.phaseGroupId) && !(e.phaseUseFlags & (kAlwaysVisible | kInverse)))
            return Skip::Phase;
        // A world state expression (an event, a boss) the client cannot evaluate: the emitter waits on it, never met.
        if (e.condition)
            return Skip::Condition;
        if (e.type == static_cast<uint32_t>(Type::Line))
            return lines || e.pointCount < 2 ? Skip::None : Skip::Line; // a line of one point plays as its point
        if (e.type != static_cast<uint32_t>(Type::Point))
            return Skip::Type;
        return Skip::None;
    }

    Place PlaceOf(float x, float y)
    {
        Place p;
        const float row = std::floor((kMapHalf - x) / kChunkSize);
        const float column = std::floor((kMapHalf - y) / kChunkSize);
        if (!(row >= 0.0f && row < kChunksPerSide && column >= 0.0f && column < kChunksPerSide))
            return p;
        p.valid = true;
        p.row = static_cast<int>(row);
        p.column = static_cast<int>(column);
        return p;
    }

    void MapIndex::Build(const Table& table, uint32_t map, bool lines)
    {
        *this = MapIndex{};
        m_map = map;
        m_built = true;
        std::vector<std::pair<uint32_t, uint32_t>> made;
        for (uint32_t i = 0; i < table.emitters.size(); ++i)
        {
            const Emitter& e = table.emitters[i];
            if (e.map != map)
                continue;
            ++m_rows;
            const Skip why = Rule(e, lines);
            if (why != Skip::None)
            {
                ++m_skipped[static_cast<size_t>(why)];
                continue;
            }
            const Place at = PlaceOf(e.position.x, e.position.y);
            if (!at.valid)
            {
                ++m_offGrid;
                continue;
            }
            made.emplace_back(ChunkKey(at.column, at.row), i);
        }
        std::stable_sort(made.begin(), made.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        m_keys.reserve(made.size());
        m_order.reserve(made.size());
        for (const auto& [key, index] : made)
        {
            m_keys.push_back(key);
            m_order.push_back(index);
        }
    }

    std::span<const uint32_t> MapIndex::InChunk(int column, int row) const
    {
        const uint32_t key = ChunkKey(column, row);
        const auto [first, last] = std::equal_range(m_keys.begin(), m_keys.end(), key);
        return {m_order.data() + (first - m_keys.begin()), static_cast<size_t>(last - first)};
    }

    Point NearestOnLine(std::span<const Point> line, const Point& to)
    {
        if (line.empty())
            return to;
        Point best = line[0];
        float bestDistance = INFINITY;
        auto consider = [&](const Point& p) {
            const float dx = p.x - to.x, dy = p.y - to.y, dz = p.z - to.z;
            const float d = dx * dx + dy * dy + dz * dz;
            if (d < bestDistance)
            {
                bestDistance = d;
                best = p;
            }
        };
        consider(line[0]);
        for (size_t i = 1; i < line.size(); ++i)
        {
            const Point& a = line[i - 1];
            const Point& b = line[i];
            const float ex = b.x - a.x, ey = b.y - a.y, ez = b.z - a.z;
            const float length = ex * ex + ey * ey + ez * ez;
            float t = 0.0f;
            if (length > 0.0f)
                t = std::clamp(((to.x - a.x) * ex + (to.y - a.y) * ey + (to.z - a.z) * ez) / length, 0.0f, 1.0f);
            consider({a.x + ex * t, a.y + ey * t, a.z + ez * t});
        }
        return best;
    }
}
