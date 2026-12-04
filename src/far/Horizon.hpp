// SPDX-License-Identifier: GPL-3.0-or-later
// A map's far map objects for the horizon: each placement once (by uniqueId, across tiles and against the low-detail
// file), which belong on the horizon from where the camera stands, and the map's occlusion heights (_occ.wdt).

#pragma once

#include "far/Obj1.hpp"
#include "far/Select.hpp"

#include <cstdint>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace wxl_modern_adt::distance
{
    inline constexpr float kTileSize = 533.33333f;
    inline constexpr float kMapCenter = 17066.666f;

    /// One far map object: its record and bounds as the far file gives them, its tile.
    struct FarObject
    {
        FarMapObjRecord record;
        FarBounds bounds;
        uint16_t tileX, tileY;
        uint8_t lodBits;
    };

    class HorizonIndex
    {
    public:
        /// A tile's far map objects, each uniqueId once; those the low-detail file places (`skip`) left to it. Returns
        /// how many were added.
        uint32_t AddTile(uint16_t x, uint16_t y, const FarSet& set, const std::unordered_set<uint32_t>& skip);
        std::span<const FarObject> Objects() const { return m_objects; }
        size_t Bytes() const { return m_objects.capacity() * sizeof(FarObject) + m_ids.size() * 16; }
        void Clear();

        uint32_t repeated = 0;   ///< records of a placement another tile already gave (one placement spans tiles)
        uint32_t lowDetail = 0;  ///< records the low-detail file already places

    private:
        std::vector<FarObject> m_objects;
        std::unordered_set<uint32_t> m_ids;
    };

    struct Candidate
    {
        uint32_t index;
        float distance;  ///< the box's nearest point to the camera
    };

    /// The objects on the horizon from `camera` (OnHorizon, each one eased by whether it was listed before), at most
    /// `max` (the largest for their distance kept), nearest first; none an `excluded` entry marks. `listed` (one
    /// entry an object) is updated.
    std::vector<Candidate> SelectHorizon(std::span<const FarObject> objects, const float (&camera)[3], float farZ,
                                         float horizonFar, const Rules& rules, std::vector<uint8_t>& listed, uint32_t max,
                                         std::span<const uint8_t> excluded = {});

    /// A map's occlusion heights (_occ.wdt: MAOI entries into MAOH, 17 x 17 heights a tile), kept from its file.
    class OccHeights
    {
    public:
        /// Reads the file; false (nothing kept) when it holds no usable tile. Entries of another size are skipped.
        bool Read(std::span<const uint8_t> file);
        /// Tile (x, y)'s 289 heights, rows along the file's z (world x), or null.
        const int16_t* Tile(uint32_t x, uint32_t y) const;
        size_t Bytes() const { return m_heights.capacity() * sizeof(int16_t); }
        uint32_t Tiles() const { return m_tiles; }
        uint32_t skipped = 0;

    private:
        std::vector<int16_t> m_heights;
        std::unordered_map<uint32_t, uint32_t> m_at;  ///< tile (64 y + x) -> first height
        uint32_t m_tiles = 0;
    };

    /// The tile's nearest and farthest distance to the camera in the ground plane.
    void TileReach(uint32_t x, uint32_t y, const float (&camera)[3], float& nearest, float& farthest);

    /// The tile's ridge as the camera sees it: the row or column of its heights most across the line of sight, the
    /// highest one (17 points, world axes).
    void Ridge(const int16_t* heights, uint32_t x, uint32_t y, const float (&camera)[3], float (&points)[17][3]);
}
