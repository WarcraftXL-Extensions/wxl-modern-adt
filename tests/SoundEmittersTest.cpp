// SPDX-License-Identifier: GPL-3.0-or-later
// The retail sound emitters: the client's grid, the rules, the lines, the index by chunk, and the rows read through the
// typed tables of wxl.db2, on made-up rows.

#include "Check.hpp"
#include "sound/Emitters.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

namespace
{
    using namespace wxl_modern_adt::sound;
    using test::Check;

    bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

    /// The client's top-left corner of a chunk (CMapChunk::Create, 0x007C64B0): x from the row, y from the column.
    Point Corner(int column, int row) { return {kMapHalf - row * kChunkSize, kMapHalf - column * kChunkSize, 0.0f}; }

    void Grid()
    {
        bool all = true;
        for (int row = 0; row < kChunksPerSide; row += 7)
            for (int column = 0; column < kChunksPerSide; column += 5)
            {
                const Point c = Corner(column, row);
                const Place p = PlaceOf(c.x - kChunkSize / 2, c.y - kChunkSize / 2);
                all = all && p.valid && p.column == column && p.row == row;
            }
        Check(all, "a chunk's middle is placed on the chunk whose corner the client computes");
        const Place middle = PlaceOf(1.0f, 1.0f);
        Check(middle.valid && middle.TileX() == 31 && middle.TileY() == 31 && middle.ChunkX() == 15 && middle.ChunkY() == 15,
              "(1, 1) lies in tile 31,31, chunk 15,15 (just north-west of the map's middle)");
        const Place south = PlaceOf(-1.0f, 2000.0f);
        Check(south.valid && south.TileY() == 32 && south.ChunkY() == 0 && south.TileX() == 28,
              "x is the row (south: tile y 32), y the column (west: tile x 28)");
        Check(!PlaceOf(17067.0f, 0.0f).valid && !PlaceOf(0.0f, -17067.0f).valid, "a point off the map has no chunk");
    }

    Emitter Make(uint32_t id, uint32_t map, float x, float y, uint32_t type = 0)
    {
        Emitter e;
        e.id = id;
        e.map = map;
        e.kit = 1000 + id;
        e.position = {x, y, 10.0f};
        e.type = type;
        return e;
    }

    void Rules()
    {
        Emitter e = Make(1, 2706, 0, 0);
        Check(Rule(e, true) == Skip::None, "a plain point is made");
        e.phaseId = 24427;
        Check(Rule(e, true) == Skip::Phase, "a phased point is left out (the client enters no retail phase)");
        e.phaseUseFlags = 0x1;
        Check(Rule(e, true) == Skip::None, "unless shown in every phase");
        e = Make(1, 2706, 0, 0);
        e.phaseGroupId = 1147;
        Check(Rule(e, true) == Skip::Phase, "a phase group too");
        e = Make(1, 2706, 0, 0);
        e.condition = 46159;
        Check(Rule(e, true) == Skip::Condition, "a world state expression leaves it out");
        e = Make(1, 2706, 0, 0, 1);
        e.pointCount = 2;
        Check(Rule(e, true) == Skip::None && Rule(e, false) == Skip::Line, "a line is made with lines on, left out with them off");
        e.pointCount = 1;
        Check(Rule(e, false) == Skip::None && !IsLine(e), "a line of one point plays as a point");
        e = Make(1, 2706, 0, 0, 7);
        Check(Rule(e, true) == Skip::Type, "an unknown type is left out");
    }

    void Lines()
    {
        const Point line[] = {{0, 0, 0}, {10, 0, 0}, {10, 10, 0}};
        Point p = NearestOnLine(line, {5, 3, 0});
        Check(Near(p.x, 5) && Near(p.y, 0), "the nearest point lies on the first segment");
        p = NearestOnLine(line, {14, 6, 0});
        Check(Near(p.x, 10) && Near(p.y, 6), "the nearest point lies on the second segment");
        p = NearestOnLine(line, {-5, -5, 0});
        Check(Near(p.x, 0) && Near(p.y, 0), "past the first point: the first point");
        const Point column[] = {{1, 1, 0}, {1, 1, 600}};
        p = NearestOnLine(column, {0, 0, 120});
        Check(Near(p.z, 120), "a vertical line is heard at the listener's height");
    }

    void Index()
    {
        Table t;
        t.emitters.push_back(Make(1, 2706, 1.0f, 1.0f));
        t.emitters.push_back(Make(2, 2706, 2.0f, 2.0f));
        t.emitters.push_back(Make(3, 2706, 1000.0f, 1.0f));
        t.emitters.push_back(Make(4, 1, 1.0f, 1.0f));
        t.emitters.push_back(Make(5, 2706, 1.0f, 1.0f));
        t.emitters.back().condition = 9;
        t.emitters.push_back(Make(6, 2706, 99999.0f, 1.0f));
        MapIndex index;
        index.Build(t, 2706, true);
        const Place p = PlaceOf(1.0f, 1.0f);
        const auto here = index.InChunk(p.column, p.row);
        Check(here.size() == 2 && here[0] == 0 && here[1] == 1, "two emitters of the chunk, in file order");
        const Place far = PlaceOf(1000.0f, 1.0f);
        Check(index.InChunk(far.column, far.row).size() == 1, "one in a chunk to the north");
        Check(index.Rows() == 5 && index.Made() == 3 && index.Skipped(Skip::Condition) == 1 && index.OffGrid() == 1,
              "5 rows of the map: 3 made, 1 on a condition, 1 off the grid; the other map's row not counted");
    }

    /// Made-up rows behind the typed tables' function tables: Count and At, the entries the reader calls.
    std::vector<WXL_Db2SoundEmittersRow> g_emitterRows;
    std::vector<WXL_Db2SoundEmitterPillPointsRow> g_pillRows;

    template <class Row>
    int RowAt(const std::vector<Row>& rows, uint32_t index, Row* out)
    {
        if (index >= rows.size())
            return 0;
        *out = rows[index];
        return 1;
    }

    WXL_Db2SoundEmittersApi EmittersApi()
    {
        WXL_Db2SoundEmittersApi api{};
        api.structSize = sizeof api;
        api.apiVersion = WXL_DB2_SOUND_EMITTERS_API_VERSION;
        api.Status = []() -> int { return 1; };
        api.Count = []() { return static_cast<uint32_t>(g_emitterRows.size()); };
        api.At = [](uint32_t index, WXL_Db2SoundEmittersRow* out) { return RowAt(g_emitterRows, index, out); };
        return api;
    }

    WXL_Db2SoundEmitterPillPointsApi PillsApi()
    {
        WXL_Db2SoundEmitterPillPointsApi api{};
        api.structSize = sizeof api;
        api.apiVersion = WXL_DB2_SOUND_EMITTER_PILL_POINTS_API_VERSION;
        api.Status = []() -> int { return 1; };
        api.Count = []() { return static_cast<uint32_t>(g_pillRows.size()); };
        api.At = [](uint32_t index, WXL_Db2SoundEmitterPillPointsRow* out) { return RowAt(g_pillRows, index, out); };
        return api;
    }

    WXL_Db2SoundEmittersRow EmitterRow(uint32_t id, uint32_t map, uint32_t type)
    {
        WXL_Db2SoundEmittersRow r{};
        r.structSize = sizeof r;
        r.id = id;
        r.mapId = map;
        r.position[0] = 566.6f, r.position[1] = 566.7f, r.position[2] = 34.3f;
        r.direction[0] = 0.0f, r.direction[1] = 0.0f, r.direction[2] = 1.0f;
        r.soundEntriesId = 273200;
        r.emitterType = type;
        return r;
    }

    WXL_Db2SoundEmitterPillPointsRow PillRow(uint32_t id, uint32_t emitter, uint32_t order, float x)
    {
        WXL_Db2SoundEmitterPillPointsRow r{};
        r.structSize = sizeof r;
        r.id = id;
        r.soundEmittersId = emitter;
        r.position[0] = x, r.position[1] = 1.0f, r.position[2] = 2.0f;
        r.pointIndex = order;
        return r;
    }

    void Reader()
    {
        g_emitterRows = {EmitterRow(23652, 2706, 0), EmitterRow(7, 2706, 1), EmitterRow(8, 1, 1)};
        g_emitterRows[0].worldStateExpressionId = 46159;
        g_emitterRows[0].phaseId = 24427;
        g_emitterRows[0].phaseGroupId = 1147;
        g_emitterRows[0].phaseUseFlags = 0x2;
        g_emitterRows[0].flags = 0x4;
        // Emitter 7's points out of order, one of an emitter the table lacks, emitter 8's single point.
        g_pillRows = {PillRow(1, 7, 2, 30.0f), PillRow(2, 7, 0, 10.0f), PillRow(3, 99, 0, 5.0f), PillRow(4, 7, 1, 20.0f),
                      PillRow(5, 8, 0, 40.0f)};
        const WXL_Db2SoundEmittersApi emitters = EmittersApi();
        const WXL_Db2SoundEmitterPillPointsApi pills = PillsApi();

        const Table t = Read(emitters, &pills);
        Check(t.emitters.size() == 3, "every SoundEmitters row is an emitter, in file order");
        const Emitter& e = t.emitters[0];
        Check(e.id == 23652 && e.map == 2706 && e.kit == 273200 && e.type == 0,
              "a row's id, its map (MapID), its kit (SoundEntriesID) and its type (EmitterType)");
        Check(Near(e.position.x, 566.6f) && Near(e.position.y, 566.7f) && Near(e.position.z, 34.3f) && Near(e.direction.z, 1.0f),
              "a row's Position and Direction");
        Check(e.condition == 46159 && e.phaseId == 24427 && e.phaseGroupId == 1147 && e.phaseUseFlags == 0x2 && e.flags == 0x4,
              "a row's WorldStateExpressionID, phase fields and Flags");
        const Emitter& line = t.emitters[1];
        Check(line.pointCount == 3 && t.points[line.firstPoint].x == 10.0f && t.points[line.firstPoint + 1].x == 20.0f &&
                  t.points[line.firstPoint + 2].x == 30.0f,
              "a line's pill points in their order along it (PointIndex)");
        Check(t.emitters[2].pointCount == 1 && t.points.size() == 4, "a pill point of an emitter the table lacks is left out");
        Check(Rule(line, false) == Skip::Line && IsLine(line), "a line read from the rows plays as a line");

        const Table alone = Read(emitters, nullptr);
        Check(alone.emitters.size() == 3 && alone.points.empty() && alone.emitters[1].pointCount == 0 &&
                  Rule(alone.emitters[1], false) == Skip::None,
              "without the pill table no line has points: each plays as its row's Position");
    }
}

int main()
{
    Grid();
    Rules();
    Lines();
    Index();
    Reader();
    return test::Result();
}
