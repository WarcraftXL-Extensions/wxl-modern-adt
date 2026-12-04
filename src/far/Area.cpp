// SPDX-License-Identifier: GPL-3.0-or-later
// What a tile's far file tells about its near doodads.

#include "far/Area.hpp"

#include "far/Match.hpp"
#include "far/Obj1.hpp"

namespace wxl_modern_adt::distance
{
    AreaTable BuildAreaTable(std::span<const uint8_t> obj1, std::span<const DoodadRecord> nearList,
                             std::span<const std::span<const uint32_t>> chunkRefs, const Thresholds& t, float share)
    {
        AreaTable table;
        for (float& top : table.chunkTop)
            top = AreaTable::kNoTop;
        table.level.assign(nearList.size(), kUnknownLevel);

        const FarSet set = ReadFarSet(obj1);
        table.problems = set.problems;
        if (set.Usable() && !set.doodadBounds.empty())
        {
            const Match match = MatchDoodads(nearList, set.doodads);
            for (size_t i = 0; i < nearList.size(); ++i)
                if (match.farOf[i] != kNone)
                    table.level[i] = static_cast<uint8_t>(SafeSizeLevel(set.doodadBounds[match.farOf[i]].LargestSide(), t, share));

            for (size_t chunk = 0; chunk < chunkRefs.size() && chunk < kTileChunks; ++chunk)
                for (uint32_t ref : chunkRefs[chunk])
                    if (ref < nearList.size() && match.farOf[ref] != kNone)
                    {
                        const float top = set.doodadBounds[match.farOf[ref]].box[5];
                        table.chunkTop[chunk] = top > table.chunkTop[chunk] ? top : table.chunkTop[chunk];
                    }
        }
        for (uint8_t level : table.level)
            table.withoutFar += level == kUnknownLevel ? 1 : 0;
        return table;
    }
}
