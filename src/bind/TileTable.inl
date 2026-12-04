// SPDX-License-Identifier: GPL-3.0-or-later
// ClearMissingRoots: each present tile's root, by its FileDataID's name or the usual one.

#pragma once

namespace wxl_modern_adt::bind
{
    template <class Exists>
    uint32_t ClearMissingRoots(uint32_t* mainFlags, uint32_t stride, const char* mapPath, const char* mapName, Exists&& exists)
    {
        uint32_t cleared = 0;
        char name[kNameSize];
        for (uint32_t i = 0; i < kTiles; ++i)
        {
            uint32_t& flags = mainFlags[i * stride];
            if (!(flags & 1))
                continue;
            TileRootName(i % 64, i / 64, mapPath, mapName, name);
            if (!exists(name))
                flags &= ~1u, ++cleared;
        }
        return cleared;
    }
}
