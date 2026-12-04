// SPDX-License-Identifier: GPL-3.0-or-later
// Retail sound emitters as rows (SoundEmitters, SoundEmitterPillPoints: the typed tables of wxl.db2), placed on the
// client's map chunks. No client code: linked by the DLL and the tests.

#pragma once

#include "wxl/db2/SoundEmitterPillPoints.h"
#include "wxl/db2/SoundEmitters.h"

#include <cstdint>
#include <span>
#include <vector>

namespace wxl_modern_adt::sound
{
    /// EmitterType: 0 a point; 1 a line through its pill points (the first is the row's Position).
    enum class Type : uint32_t
    {
        Point = 0,
        Line = 1,
    };

    struct Point
    {
        float x, y, z;
    };

    struct Emitter
    {
        uint32_t id = 0;
        uint32_t kit = 0; ///< SoundEntriesID: a SoundKit id
        uint32_t map = 0;
        Point position{};
        Point direction{};
        uint32_t type = 0;
        uint32_t phaseId = 0;
        uint32_t phaseGroupId = 0;
        uint32_t phaseUseFlags = 0;
        uint32_t flags = 0;
        uint32_t condition = 0; ///< WorldStateExpressionID
        uint32_t firstPoint = 0; ///< into Table::points, in PointIndex order
        uint32_t pointCount = 0;
    };

    struct Table
    {
        std::vector<Emitter> emitters;
        std::vector<Point> points;
    };

    /// Every emitter of every map (each SoundEmitters row in file order, its MapID the map), with its line's points when
    /// the SoundEmitterPillPoints table is given.
    Table Read(const WXL_Db2SoundEmittersApi& emitters, const WXL_Db2SoundEmitterPillPointsApi* pills);

    /// Why an emitter is not made.
    enum class Skip : uint8_t
    {
        None,
        Phase,     ///< a retail phase (PhaseID or PhaseGroupID) the client never enters
        Condition, ///< a WorldStateExpression the client cannot evaluate
        Line,      ///< a line, with lines turned off
        Type,      ///< an EmitterType neither point nor line
        Count,
    };

    /// The emitter is made, or why not. Lines kept when `lines` (played from their point nearest the listener).
    Skip Rule(const Emitter& emitter, bool lines);

    /// Plays as a line: a line type with at least two points.
    inline bool IsLine(const Emitter& e) { return e.type == static_cast<uint32_t>(Type::Line) && e.pointCount >= 2; }

    // The client's grid (CMapChunk::Create, 0x007C64B0): a chunk's top-left corner is
    // (17066.666 - row * 33.333332, 17066.666 - column * 33.333332) in game coordinates (x north, y west), its column and
    // row (CMapChunk::m_cOffset at +0x34) counted over the whole map, 16 to a tile.
    inline constexpr float kMapHalf = 17066.666f;
    inline constexpr float kChunkSize = 33.333332f;
    inline constexpr int kChunksPerSide = 1024;

    /// Where a point of the map lies: its tile (the file's _X_Y) and chunk within it.
    struct Place
    {
        bool valid = false;
        int column = 0; ///< over the map, 0..1023 (m_cOffset.x)
        int row = 0;    ///< over the map, 0..1023 (m_cOffset.y)
        int TileX() const { return column / 16; }
        int TileY() const { return row / 16; }
        int ChunkX() const { return column % 16; } ///< m_aIndex.x
        int ChunkY() const { return row % 16; }    ///< m_aIndex.y
    };

    /// The chunk holding game coordinates (x, y).
    Place PlaceOf(float x, float y);

    /// One key per chunk of the map.
    inline uint32_t ChunkKey(int column, int row) { return static_cast<uint32_t>(row) * kChunksPerSide + static_cast<uint32_t>(column); }

    /// One map's emitters, by the chunk that holds them.
    class MapIndex
    {
    public:
        /// The map's emitters by chunk; `lines` as Rule.
        void Build(const Table& table, uint32_t map, bool lines);

        uint32_t Map() const { return m_map; }
        bool Built() const { return m_built; }
        /// The made emitters of one chunk (indices into the table).
        std::span<const uint32_t> InChunk(int column, int row) const;
        /// The map's rows, those placed off the map's grid, and those skipped by reason.
        uint32_t Rows() const { return m_rows; }
        uint32_t OffGrid() const { return m_offGrid; }
        uint32_t Skipped(Skip why) const { return m_skipped[static_cast<size_t>(why)]; }
        uint32_t Made() const { return static_cast<uint32_t>(m_order.size()); }

    private:
        uint32_t m_map = 0;
        bool m_built = false;
        uint32_t m_rows = 0;
        uint32_t m_offGrid = 0;
        uint32_t m_skipped[static_cast<size_t>(Skip::Count)] = {};
        std::vector<uint32_t> m_keys;  ///< sorted chunk keys, one per made emitter
        std::vector<uint32_t> m_order; ///< emitter indices in key order
    };

    /// The point of a line (its points in order) nearest `to`. Not confirmed: a retail line emitter is heard from its nearest point.
    Point NearestOnLine(std::span<const Point> line, const Point& to);
}
