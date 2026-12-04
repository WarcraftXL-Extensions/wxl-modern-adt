// SPDX-License-Identifier: GPL-3.0-or-later
// The retail sound emitters: the client's grid, the rules, the lines, the index by chunk on made-up rows; with the retail
// tables (WXL_SOUND_DB2: the folder holding soundemitters.db2 and soundemitterpillpoints.db2, read by wxl-db2's decoder)
// map 2706's rows; with the map's files (WXL_SOUND_MAP: a world/maps/2706 folder) each emitter's chunk and tile against the
// files' own chunk corners, and the frame against the doodads and map objects placed around the emitters.

#include "Check.hpp"
#include "sound/Emitters.hpp"

#ifdef WXL_SOUND_DB2_DECODE
#include "table/Db2Table.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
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

#ifdef WXL_SOUND_DB2_DECODE
    std::vector<uint8_t> Bytes(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    /// wxl-db2's decoded table as the reader's rows.
    class TableRows final : public Rows
    {
    public:
        explicit TableRows(const wxl_db2::Table& t) : m_t(t) {}
        uint32_t Count() const override { return static_cast<uint32_t>(m_t.Rows().size()); }
        uint32_t Value(uint32_t row, const char* field, uint32_t element) const override { return m_t.Value(m_t.Rows()[row], field, element); }
        uint32_t ParentId(uint32_t row) const override { return m_t.Rows()[row].parentId; }

    private:
        const wxl_db2::Table& m_t;
    };

    template <size_t N>
    bool Decode(wxl_db2::Table& t, const std::string& folder, const char* file, uint32_t layout, const Column (&columns)[N])
    {
        std::vector<wxl_db2::Field> fields;
        for (const Column& c : columns)
            fields.push_back({c.name, c.elements});
        const char* name = std::strrchr(file, '\\') + 1;
        const wxl_db2::Definition definition{name, file, layout, fields};
        const std::vector<uint8_t> bytes = Bytes(folder + "/" + name);
        std::string error;
        const bool ok = !bytes.empty() && t.LoadBytes(definition, bytes.data(), bytes.size(), &error);
        if (!ok)
            std::printf("     %s: %s\n", name, error.c_str());
        return ok;
    }

    Table g_retail;

    struct Tile
    {
        std::map<std::pair<int, int>, Point> corners; ///< MCNK (IndexX, IndexY) -> header position
        std::vector<Point> placements;                ///< MDDF and MODF positions in game coordinates
    };

    template <class F>
    void Walk(const std::vector<uint8_t>& s, F&& each)
    {
        for (size_t p = 0; p + 8 <= s.size();)
        {
            uint32_t size;
            std::memcpy(&size, &s[p + 4], 4);
            if (p + 8 + size > s.size())
                break;
            each(std::string(reinterpret_cast<const char*>(&s[p]), 4), &s[p + 8], size);
            p += 8 + size;
        }
    }

    /// A tile's chunk corners (MCNK header: IndexX +0x04, IndexY +0x08, position +0x68) and placements (_obj0's MDDF
    /// position +0x08, 36 bytes a record; MODF +0x08, 64 bytes), turned as CMapChunk::CreateRefs (0x007C6150) turns them:
    /// x = 17066.666 - the file's z, y = 17066.666 - the file's x, z the file's y.
    bool ReadTile(const std::string& folder, int x, int y, Tile& tile)
    {
        const std::string base = folder + "/2706_" + std::to_string(x) + "_" + std::to_string(y);
        const std::vector<uint8_t> root = Bytes(base + ".adt");
        if (root.empty())
            return false;
        Walk(root, [&](const std::string& tag, const uint8_t* data, uint32_t) {
            if (tag != "KNCM")
                return;
            uint32_t ix, iy;
            float pos[3];
            std::memcpy(&ix, data + 0x04, 4);
            std::memcpy(&iy, data + 0x08, 4);
            std::memcpy(pos, data + 0x68, 12);
            tile.corners[{static_cast<int>(ix), static_cast<int>(iy)}] = {pos[0], pos[1], pos[2]};
        });
        Walk(Bytes(base + "_obj0.adt"), [&](const std::string& tag, const uint8_t* data, uint32_t size) {
            const uint32_t record = tag == "FDDM" ? 36 : tag == "FDOM" ? 64 : 0;
            for (uint32_t i = 0; record && (i + 1) * record <= size; ++i)
            {
                float pos[3];
                std::memcpy(pos, data + i * record + 8, 12);
                tile.placements.push_back({kMapHalf - pos[2], kMapHalf - pos[0], pos[1]});
            }
        });
        return true;
    }

    float Median(std::vector<float> v)
    {
        if (v.empty())
            return INFINITY;
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    }

    void Map2706(const char* folder)
    {
        wxl_db2::Table emitters, pills;
        const bool read = Decode(emitters, folder, kEmitterFile, kEmitterLayout, kEmitterColumns) &&
                          Decode(pills, folder, kPillFile, kPillLayout, kPillColumns);
        Check(read, "soundemitters.db2 and soundemitterpillpoints.db2 decoded with the 12.1.7 layouts");
        if (!read)
            return;
        const TableRows emitterRows(emitters), pillRows(pills);
        g_retail = Read(emitterRows, &pillRows);
        Check(g_retail.emitters.size() == 25992, "25992 emitters in the table");

        uint32_t rows = 0, points = 0, lines = 0, lineStarts = 0;
        std::set<uint32_t> kits;
        const Emitter* first = nullptr;
        for (const Emitter& e : g_retail.emitters)
        {
            if (e.map != 2706)
                continue;
            ++rows;
            kits.insert(e.kit);
            points += e.type == 0;
            lines += e.type == 1;
            if (e.type == 1 && e.pointCount)
            {
                const Point& p0 = g_retail.points[e.firstPoint];
                lineStarts += Near(p0.x, e.position.x, 0.01f) && Near(p0.y, e.position.y, 0.01f) && Near(p0.z, e.position.z, 0.01f);
            }
            if (e.id == 23652)
                first = &e;
        }
        std::printf("     map 2706: %u rows, %zu kits, %u points, %u lines\n", rows, kits.size(), points, lines);
        Check(rows == 852, "852 emitters on map 2706 (MapID from the relationship block)");
        Check(kits.size() == 153, "153 sound kits among them");
        Check(points == 497 && lines == 355, "497 points and 355 lines (EmitterType, field 6)");
        Check(lineStarts == 355, "each line's first pill point is its row's Position");
        Check(first && first->kit == 273200 && Near(first->position.x, 566.6f, 0.1f) && Near(first->position.y, 566.7f, 0.1f) &&
                  Near(first->position.z, 34.3f, 0.1f),
              "row 23652 ('ZoneTone - Chunk 2 - 4J - Loop B'): kit 273200 (field 4) at (566.6, 566.7, 34.3) (field 1)");

        MapIndex index;
        index.Build(g_retail, 2706, true);
        std::printf("     made %u, phased %u, on a condition %u, off the grid %u\n", index.Made(), index.Skipped(Skip::Phase),
                    index.Skipped(Skip::Condition), index.OffGrid());
        Check(index.Made() == 807 && index.Skipped(Skip::Phase) == 16 && index.Skipped(Skip::Condition) == 29 && index.OffGrid() == 0,
              "807 made; 16 phased (PhaseID, field 7) and 29 on a world state (field 5) left out");
        MapIndex noLines;
        noLines.Build(g_retail, 2706, false);
        Check(noLines.Skipped(Skip::Line) > 0 && noLines.Made() + noLines.Skipped(Skip::Line) == index.Made(),
              "with lines off the lines are counted, not made");
    }

    void Frame(const char* folder)
    {
        MapIndex index;
        index.Build(g_retail, 2706, true);
        std::map<std::pair<int, int>, Tile> tiles;
        uint32_t made = 0, inTile = 0, inCorner = 0;
        std::map<std::pair<int, int>, uint32_t> perTile;
        std::vector<float> right, swapped;
        for (uint32_t i = 0; i < g_retail.emitters.size(); ++i)
        {
            const Emitter& e = g_retail.emitters[i];
            if (e.map != 2706 || Rule(e, true) != Skip::None)
                continue;
            ++made;
            const Place p = PlaceOf(e.position.x, e.position.y);
            const std::pair<int, int> key{p.TileX(), p.TileY()};
            auto found = tiles.find(key);
            if (found == tiles.end())
            {
                Tile t;
                if (!ReadTile(folder, key.first, key.second, t))
                    continue;
                found = tiles.emplace(key, std::move(t)).first;
            }
            ++inTile;
            ++perTile[key];
            // The chunk the client makes it with: its file corner holds the point (x down from the corner's x, y likewise).
            const auto corner = found->second.corners.find({p.ChunkX(), p.ChunkY()});
            if (corner != found->second.corners.end() && e.position.x <= corner->second.x + 0.01f &&
                e.position.x > corner->second.x - kChunkSize - 0.01f && e.position.y <= corner->second.y + 0.01f &&
                e.position.y > corner->second.y - kChunkSize - 0.01f)
                ++inCorner;
            // The nearest placement around the point, the frame as read and with x and y exchanged.
            if (e.type != 0)
                continue;
            float best = INFINITY, bestSwapped = INFINITY;
            for (const auto& [_, t] : tiles)
                for (const Point& q : t.placements)
                {
                    best = std::min(best, std::hypot(q.x - e.position.x, q.y - e.position.y, q.z - e.position.z));
                    bestSwapped = std::min(bestSwapped, std::hypot(q.x - e.position.y, q.y - e.position.x, q.z - e.position.z));
                }
            right.push_back(best);
            swapped.push_back(bestSwapped);
        }
        for (const auto& [tile, count] : perTile)
            std::printf("     tile %d,%d: %u\n", tile.first, tile.second, count);
        std::printf("     %u made, %u on a tile of the map, %u inside their chunk's corner\n", made, inTile, inCorner);
        Check(inTile == made, "every made emitter lies on a tile the map has (its _X_Y from the column and row)");
        Check(inCorner == inTile, "each lies inside the chunk the client makes it with (the file's MCNK position, +0x68)");
        const float r = Median(right), s = Median(swapped);
        std::printf("     nearest placement, median: %.1f yd as read, %.1f yd with x and y exchanged\n", r, s);
        Check(r < 15.0f && s > 2.0f * r, "the frame is the placements' (game coordinates): emitters sit among the doodads");
    }
#endif
}

int main()
{
    Grid();
    Rules();
    Lines();
    Index();
#ifdef WXL_SOUND_DB2_DECODE
    const char* db2 = std::getenv("WXL_SOUND_DB2");
    const char* map = std::getenv("WXL_SOUND_MAP");
    if (db2 && *db2)
    {
        Map2706(db2);
        if (map && *map && !g_retail.emitters.empty() && std::filesystem::is_directory(map))
            Frame(map);
        else
            std::printf("skipped: the frame against the placements needs WXL_SOUND_MAP (an existing world/maps/2706 folder)\n");
    }
    else
        std::printf("skipped: map 2706's rows need WXL_SOUND_DB2\n");
#else
    std::printf("skipped: the retail tables need WXL_DB2_SOURCE (wxl-db2's decoder)\n");
#endif
    return test::Result();
}
