// SPDX-License-Identifier: GPL-3.0-or-later
// What a tile's far file tells about its near doodads before any model loads: each one's fade level from its far
// bounds, and how high each chunk's doodads reach (the client raises a chunk's box to them once they load).

#pragma once

#include "far/Records.hpp"
#include "far/Select.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace wxl_modern_adt::distance
{
    inline constexpr uint8_t kUnknownLevel = 0xFF;
    inline constexpr uint32_t kTileChunks = 256;

    struct AreaTable
    {
        /// For each near doodad (MDDF index): its fade level from its far bounds (SafeSizeLevel), or kUnknownLevel when
        /// the far file gives none (no record, no bounds): such a doodad is made at once, as the client makes it.
        std::vector<uint8_t> level;
        /// For each chunk: the highest top of its doodads' far boxes, or kNoTop.
        float chunkTop[kTileChunks];
        uint32_t problems = 0;    ///< the far file's (Obj1.hpp)
        uint32_t withoutFar = 0;  ///< near doodads given kUnknownLevel

        static constexpr float kNoTop = -3.4028235e38f;
        size_t Bytes() const { return level.capacity() + sizeof chunkTop; }
    };

    /// The table of a tile from its far file, its near doodads and each chunk's doodad refs (MCRD, indices into
    /// `near`; an index past it is ignored). `t` and `share` as SafeSizeLevel.
    AreaTable BuildAreaTable(std::span<const uint8_t> obj1, std::span<const DoodadRecord> nearList,
                             std::span<const std::span<const uint32_t>> chunkRefs, const Thresholds& t, float share);
}
